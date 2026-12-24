/**
@file   AmiClient.h
@brief  Minimaler Asterisk-Manager-Client zur Abfrage des ASL-Linkstatus
@author DG7AA
@date   2026-12-19

Fragt zyklisch "RptStatus / XStat" einer ASL-Node ab und wertet die Variable
RPT_ALINKS aus (verbundene Nodes, Modus, Tastzustand).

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

#ifndef AMI_CLIENT_INCLUDED
#define AMI_CLIENT_INCLUDED

#include <stdint.h>
#include <map>
#include <string>
#include <sigc++/sigc++.h>

#include <AsyncTcpClient.h>

namespace Async
{
  class Timer;
};

class AmiClient : public sigc::trackable
{
  public:
    struct Link
    {
      char  mode;     ///< T=transceive, R=monitor, C=connecting, ...
      bool  keyed;    ///< Node sendet gerade
    };
    typedef std::map<std::string, Link> LinkMap;

    AmiClient(const std::string& host, uint16_t port,
              const std::string& user, const std::string& secret,
              const std::string& node, int poll_ms);
    ~AmiClient(void);

    void start(void);

    /// Wird nach jeder erfolgreichen Abfrage mit dem aktuellen Stand gesendet
    sigc::signal<void(const LinkMap&)> linksUpdated;

    /// AMI-Verbindung hergestellt (true) / verloren (false)
    sigc::signal<void(bool)> connectionState;

  private:
    std::string               m_host;
    uint16_t                  m_port;
    std::string               m_user;
    std::string               m_secret;
    std::string               m_node;
    int                       m_poll_ms;
    Async::TcpClient<>        *m_con;
    Async::Timer              *m_poll_timer;
    Async::Timer              *m_reconnect_timer;
    std::string               m_rxbuf;
    bool                      m_logged_in;
    bool                      m_greeted;
    bool                      m_req_pending;
    bool                      m_err_reported;
    unsigned                  m_action_id;

    void connectNow(void);
    void onConnected(void);
    void onDisconnected(Async::TcpConnection *con,
                        Async::TcpConnection::DisconnectReason reason);
    int  onData(Async::TcpConnection *con, void *buf, int count);
    void handleBlock(const std::string& block);
    void onPollTimer(Async::Timer *t);
    void onReconnectTimer(Async::Timer *t);
    void send(const std::string& msg);
    static bool parseAlinks(const std::string& val, LinkMap& links);

    AmiClient(const AmiClient&);
    AmiClient& operator=(const AmiClient&);
};

#endif /* AMI_CLIENT_INCLUDED */
