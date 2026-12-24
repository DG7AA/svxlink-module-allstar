/**
@file   AmiClient.cpp
@brief  Minimaler Asterisk-Manager-Client zur Abfrage des ASL-Linkstatus
@author DG7AA
@date   2026-12-19

\verbatim
SvxLink ModuleAllStar - AllStarLink (chan_usrp) connection module
Copyright (C) 2026  Peter / DG7AA

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
\endverbatim
*/

#include <cctype>
#include <iostream>
#include <sstream>

#include <AsyncTimer.h>

#include "AmiClient.h"

using namespace std;
using namespace Async;


AmiClient::AmiClient(const string& host, uint16_t port,
                     const string& user, const string& secret,
                     const string& node, int poll_ms)
  : m_host(host), m_port(port), m_user(user), m_secret(secret),
    m_node(node), m_poll_ms(poll_ms), m_con(0), m_poll_timer(0),
    m_reconnect_timer(0), m_logged_in(false), m_greeted(false),
    m_req_pending(false), m_err_reported(false), m_action_id(0)
{
  if (m_poll_ms < 250)
  {
    m_poll_ms = 250;
  }
  m_con = new TcpClient<>(8192);
  m_con->connected.connect(mem_fun(*this, &AmiClient::onConnected));
  m_con->disconnected.connect(mem_fun(*this, &AmiClient::onDisconnected));
  m_con->dataReceived.connect(mem_fun(*this, &AmiClient::onData));

  m_poll_timer = new Timer(m_poll_ms, Timer::TYPE_PERIODIC, false);
  m_poll_timer->expired.connect(mem_fun(*this, &AmiClient::onPollTimer));

  m_reconnect_timer = new Timer(10000, Timer::TYPE_ONESHOT, false);
  m_reconnect_timer->expired.connect(
      mem_fun(*this, &AmiClient::onReconnectTimer));
} /* AmiClient::AmiClient */


AmiClient::~AmiClient(void)
{
  delete m_reconnect_timer;
  delete m_poll_timer;
  delete m_con;
} /* AmiClient::~AmiClient */


void AmiClient::start(void)
{
  connectNow();
} /* AmiClient::start */


void AmiClient::connectNow(void)
{
  m_rxbuf.clear();
  m_logged_in = false;
  m_greeted = false;
  m_req_pending = false;
  m_con->connect(m_host, m_port);
} /* AmiClient::connectNow */


void AmiClient::onConnected(void)
{
  // Login wird nach der Begrüßungszeile gesendet (siehe onData)
} /* AmiClient::onConnected */


void AmiClient::onDisconnected(TcpConnection *con,
                               TcpConnection::DisconnectReason reason)
{
  m_poll_timer->setEnable(false);
  if (m_logged_in)
  {
    cout << "AllStar: AMI-Verbindung zu " << m_host << ":" << m_port
         << " verloren" << endl;
    connectionState(false);
  }
  else if (!m_err_reported)
  {
    cout << "AllStar: AMI-Verbindung zu " << m_host << ":" << m_port
         << " nicht möglich (" << TcpConnection::disconnectReasonStr(reason)
         << "), neuer Versuch alle 10 s" << endl;
    m_err_reported = true;
  }
  m_logged_in = false;
  m_reconnect_timer->setEnable(false);
  m_reconnect_timer->setEnable(true);
} /* AmiClient::onDisconnected */


void AmiClient::onReconnectTimer(Timer *t)
{
  m_reconnect_timer->setEnable(false);
  connectNow();
} /* AmiClient::onReconnectTimer */


int AmiClient::onData(TcpConnection *con, void *buf, int count)
{
  m_rxbuf.append(static_cast<char *>(buf), count);

  if (!m_greeted)
  {
    size_t eol = m_rxbuf.find("\r\n");
    if (eol == string::npos)
    {
      return count;
    }
    m_rxbuf.erase(0, eol + 2);      // "Asterisk Call Manager/x.y"
    m_greeted = true;
    send("Action: Login\r\nUsername: " + m_user + "\r\nSecret: " + m_secret +
         "\r\nEvents: off\r\n\r\n");
  }

  size_t end;
  while ((end = m_rxbuf.find("\r\n\r\n")) != string::npos)
  {
    string block = m_rxbuf.substr(0, end + 2);
    m_rxbuf.erase(0, end + 4);
    handleBlock(block);
  }
  if (m_rxbuf.size() > 65536)       // Schutz gegen Müll
  {
    m_rxbuf.clear();
  }
  return count;
} /* AmiClient::onData */


void AmiClient::handleBlock(const string& block)
{
  if (!m_logged_in)
  {
    if (block.find("Response: Success") != string::npos)
    {
      m_logged_in = true;
      m_err_reported = false;
      cout << "AllStar: AMI verbunden mit " << m_host << ":" << m_port
           << " (Node " << m_node << ")" << endl;
      connectionState(true);
      m_poll_timer->setEnable(true);
      onPollTimer(0);
    }
    else if (block.find("Response: Error") != string::npos)
    {
      cout << "AllStar: AMI-Login fehlgeschlagen (AMI_USER/AMI_SECRET prüfen)"
           << endl;
      m_err_reported = true;
      m_con->disconnect();
      m_reconnect_timer->setEnable(false);
      m_reconnect_timer->setEnable(true);
    }
    return;
  }

  if (block.find("Event:") == 0)
  {
    return;                          // Events ignorieren
  }

  m_req_pending = false;

  if (block.find("Response: Error") != string::npos)
  {
    if (!m_err_reported)
    {
      cout << "AllStar: AMI-Abfrage für Node " << m_node
           << " fehlgeschlagen (ASL_NODE prüfen)" << endl;
      m_err_reported = true;
    }
    return;
  }

  LinkMap links;
  LinkMap conn_links;
  bool have_alinks = false;
  istringstream is(block);
  string line;
  while (getline(is, line))
  {
    if (!line.empty() && line[line.size()-1] == '\r')
    {
      line.erase(line.size()-1);
    }
    const string key = "Var: RPT_ALINKS=";
    if (line.compare(0, key.size(), key) == 0)
    {
      have_alinks = parseAlinks(line.substr(key.size()), links);
    }
    else if (line.compare(0, 6, "Conn: ") == 0)
    {
        // Fallback, falls RPT_ALINKS (noch) nicht gesetzt ist
      istringstream ls(line.substr(6));
      string name;
      ls >> name;
      if (!name.empty() && isdigit(static_cast<unsigned char>(name[0])))
      {
        Link l;
        l.mode = 'T';
        l.keyed = false;
        conn_links[name] = l;
      }
    }
  }
  if (!have_alinks)
  {
    links = conn_links;
  }
  if (block.find("Node: " + m_node) != string::npos)
  {
    m_err_reported = false;
    linksUpdated(links);
  }
} /* AmiClient::handleBlock */


void AmiClient::onPollTimer(Timer *t)
{
  if (!m_logged_in || m_req_pending)
  {
    return;
  }
  ostringstream os;
  os << "Action: RptStatus\r\nCommand: XStat\r\nNode: " << m_node
     << "\r\nActionID: " << ++m_action_id << "\r\n\r\n";
  m_req_pending = true;
  send(os.str());
} /* AmiClient::onPollTimer */


void AmiClient::send(const string& msg)
{
  if (m_con->isConnected())
  {
    m_con->write(msg.data(), msg.size());
  }
} /* AmiClient::send */


bool AmiClient::parseAlinks(const string& val, LinkMap& links)
{
    // Format: "<n>,<node><mode><keyed>,..."   z.B. "2,50015TU,55553TK"
    //         "0" wenn keine Links bestehen
  istringstream is(val);
  string tok;
  bool first = true;
  while (getline(is, tok, ','))
  {
    if (first)
    {
      first = false;
      continue;                      // Anzahl
    }
    if (tok.size() < 3)
    {
      continue;
    }
    string name = tok.substr(0, tok.size() - 2);
    if (name == "000000")
    {
      continue;                      // Platzhalter bei Überlauf
    }
    Link l;
    l.mode = tok[tok.size() - 2];
    l.keyed = (tok[tok.size() - 1] == 'K');
    links[name] = l;
  }
  return true;
} /* AmiClient::parseAlinks */
