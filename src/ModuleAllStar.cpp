/**
@file   ModuleAllStar.cpp
@brief  SvxLink-Modul: Verbindung zu AllStarLink über chan_usrp
@author DG7AA
@date   2026-12-18

Aktivierung per DTMF "<ID>#" (z.B. 88#), Deaktivierung mit "#".
Timeout (TIMEOUT) läuft nur ohne bestehende ASL-Verbindung (wie EchoLink).
Im Modul: <Ziffern># wird als "*<Ziffern>#" per DTMF an ASL gesendet,
z.B. 355553# = verbinden mit 55553, 155553# = trennen.
Solange das Modul aktiv ist, schaltet MUTE_LOGIC_LINKING=1 die Logik-Links
(z.B. ReflectorLogic / FM-Funknetz) stumm – wie beim EchoLink-Modul.

Konfiguration [ModuleAllStar]:
  ASL_HOST=127.0.0.1     IP des Asterisk/app_rpt-Servers
  ASL_PORT=32001         MYPORT aus USRP/HISIP:HISPORT:MYPORT
  LISTEN_PORT=34001      HISPORT aus USRP/HISIP:HISPORT:MYPORT
  BIND_ADDR=127.0.0.1    lokale Bind-Adresse (0.0.0.0 bei getrennten Hosts)
  RX_TIMEOUT=300         ms ohne ASL-Audio -> Übertragungsende
  PREBUF_MS=60           Jitterpuffer Richtung Sender
  TX_GAIN=0              dB, Relais -> AllStar
  RX_GAIN=0              dB, AllStar -> Relais
  DTMF_TAIL_MS=800       Nachlauf nach DTMF-Befehlen in ms
  DISCONNECT_ALL_CMD=1   Kurzbefehl im Modul: alle Verbindungen trennen
  DISCONNECT_ALL_DTMF=*76  an ASL gesendete Folge (ASL: 76 = ilink,6)
  DISCONNECT_ON_EXIT=1   beim Beenden des Moduls alle Verbindungen trennen
  LOCAL_TIMEOUT=600      Sekunden ohne lokale Aktivität -> Modul beenden (0 = aus)
  ASL_NODE=              eigene ASL-Nodenummer (für AMI)
  AMI_HOST=              Asterisk Manager, Standard = ASL_HOST
  AMI_PORT=5038
  AMI_USER= / AMI_SECRET=  AMI-Zugang (leer = AMI aus)
  AMI_POLL_MS=1000       Abfrageintervall
  STATUS_FILE=/dev/shm/svxlink_allstar.json  Zustand für Dashboards (leer = aus)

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

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

#include <AsyncConfig.h>
#include <AsyncTimer.h>
#include <cstdio>
#include <ctime>
#include <unistd.h>
#include <sys/stat.h>
#include <AsyncAudioSelector.h>
#include <AsyncAudioFifo.h>
#include <AsyncAudioDecimator.h>
#include <AsyncAudioInterpolator.h>
#include <AsyncIpAddress.h>

#include "version/MODULE_ALLSTAR.h"
#include "ModuleAllStar.h"
#include "UsrpLink.h"
#include "multirate_filter_coeff.h"

using namespace std;
using namespace Async;


extern "C" {
  Module *module_init(void *dl_handle, Logic *logic, const char *cfg_name)
  {
    return new ModuleAllStar(dl_handle, logic, cfg_name);
  }
} /* extern "C" */


ModuleAllStar::ModuleAllStar(void *dl_handle, Logic *logic,
                             const string& cfg_name)
  : Module(dl_handle, logic, cfg_name), usrp(0), audio_selector(0),
    audio_fifo(0), down_sampler(0), up_sampler(0),
    sql_open(false), disc_all_cmd("1"), disc_all_dtmf("*76"),
    disc_on_exit(true), local_timer(0), ami(0), ami_first(true), ami_known(false),
    ami_state("off"), status_timer(0)
{
  cout << "\tModule AllStar v" MODULE_ALLSTAR_VERSION " starting...\n";
} /* ModuleAllStar */


ModuleAllStar::~ModuleAllStar(void)
{
  moduleCleanup();
} /* ~ModuleAllStar */


bool ModuleAllStar::initialize(void)
{
  if (!Module::initialize())
  {
    return false;
  }

  string asl_host("127.0.0.1");
  string bind_addr("127.0.0.1");
  unsigned asl_port = 32001;
  unsigned listen_port = 34001;
  int rx_timeout = 300;
  int prebuf_ms = 60;
  float tx_gain = 0.0f;
  float rx_gain = 0.0f;
  int dtmf_tail_ms = 800;
  cfg().getValue(cfgName(), "ASL_HOST", asl_host);
  cfg().getValue(cfgName(), "ASL_PORT", asl_port);
  cfg().getValue(cfgName(), "LISTEN_PORT", listen_port);
  cfg().getValue(cfgName(), "BIND_ADDR", bind_addr);
  cfg().getValue(cfgName(), "RX_TIMEOUT", rx_timeout);
  cfg().getValue(cfgName(), "PREBUF_MS", prebuf_ms);
  cfg().getValue(cfgName(), "TX_GAIN", tx_gain);
  cfg().getValue(cfgName(), "RX_GAIN", rx_gain);
  cfg().getValue(cfgName(), "DTMF_TAIL_MS", dtmf_tail_ms);
  cfg().getValue(cfgName(), "DISCONNECT_ALL_CMD", disc_all_cmd);
  cfg().getValue(cfgName(), "DISCONNECT_ALL_DTMF", disc_all_dtmf);
  cfg().getValue(cfgName(), "DISCONNECT_ON_EXIT", disc_on_exit);
  int local_timeout = 600;
  cfg().getValue(cfgName(), "LOCAL_TIMEOUT", local_timeout);
  if (local_timeout > 0)
  {
    local_timer = new Timer(local_timeout * 1000, Timer::TYPE_ONESHOT, false);
    local_timer->expired.connect(mem_fun(*this, &ModuleAllStar::onLocalTimeout));
  }

  IpAddress remote_ip(asl_host);
  if (remote_ip.isEmpty())
  {
    cerr << "*** ERROR: " << cfgName() << "/ASL_HOST muss eine IP-Adresse sein\n";
    return false;
  }

  usrp = new UsrpLink;
  if (!usrp->initialize(remote_ip, asl_port, listen_port,
                        IpAddress(bind_addr), rx_timeout))
  {
    return false;
  }
  usrp->setGains(tx_gain, rx_gain);
  usrp->rxStateChanged.connect(
      sigc::hide(mem_fun(*this, &ModuleAllStar::writeStatus)));
  usrp->setDtmfTail(dtmf_tail_ms);

    // RX (SvxLink, intern) -> ASL (8 kHz)
#if INTERNAL_SAMPLE_RATE == 16000
  down_sampler = new AudioDecimator(2, coeff_16_8, coeff_16_8_taps);
  down_sampler->registerSink(usrp);
  AudioSink::setHandler(down_sampler);
#else
  AudioSink::setHandler(usrp);
#endif

    // ASL (8 kHz) -> TX (SvxLink, intern)
  audio_selector = new AudioSelector;
#if INTERNAL_SAMPLE_RATE == 16000
  up_sampler = new AudioInterpolator(2, coeff_16_8, coeff_16_8_taps);
  usrp->registerSink(up_sampler);
  audio_selector->addSource(up_sampler);
  audio_selector->enableAutoSelect(up_sampler, 0);
#else
  audio_selector->addSource(usrp);
  audio_selector->enableAutoSelect(usrp, 0);
#endif
  audio_fifo = new AudioFifo(INTERNAL_SAMPLE_RATE * 2);   // max. 2 s
  audio_fifo->setPrebufSamples(prebuf_ms * INTERNAL_SAMPLE_RATE / 1000);
  audio_fifo->registerSource(audio_selector);
  AudioSource::setHandler(audio_fifo);

    // Optional: Linkstatus per Asterisk Manager Interface abfragen
  string ami_host(asl_host);
  unsigned ami_port = 5038;
  string ami_user, ami_secret, asl_node;
  int ami_poll_ms = 1000;
  cfg().getValue(cfgName(), "AMI_HOST", ami_host);
  cfg().getValue(cfgName(), "AMI_PORT", ami_port);
  cfg().getValue(cfgName(), "AMI_USER", ami_user);
  cfg().getValue(cfgName(), "AMI_SECRET", ami_secret);
  cfg().getValue(cfgName(), "AMI_POLL_MS", ami_poll_ms);
  cfg().getValue(cfgName(), "ASL_NODE", asl_node);
  status_file = "/dev/shm/svxlink_allstar.json";
  cfg().getValue(cfgName(), "STATUS_FILE", status_file);
  own_node = asl_node;
  if (!ami_user.empty() && !asl_node.empty())
  {
    ami = new AmiClient(ami_host, ami_port, ami_user, ami_secret, asl_node,
                        ami_poll_ms);
    ami->linksUpdated.connect(mem_fun(*this, &ModuleAllStar::onAmiLinks));
    ami->connectionState.connect(mem_fun(*this, &ModuleAllStar::onAmiState));
    ami_state = "connecting";
    ami->start();
    cout << "\tAllStar AMI: " << ami_host << ":" << ami_port
         << ", Node " << asl_node << endl;
    cout << "AllStar: Connected nodes: unknown" << endl;
  }

  if (!status_file.empty())
  {
    status_timer = new Timer(5000, Timer::TYPE_PERIODIC);
    status_timer->expired.connect(mem_fun(*this, &ModuleAllStar::onStatusTimer));
    writeStatus();
    cout << "\tAllStar Statusdatei: " << status_file << endl;
  }

  cout << "\tAllStar USRP: sende an " << asl_host << ":" << asl_port
       << ", lausche auf " << bind_addr << ":" << listen_port
       << ", TX_GAIN " << tx_gain << " dB, RX_GAIN " << rx_gain << " dB" << endl;

  return true;
} /* initialize */


void ModuleAllStar::moduleCleanup(void)
{
  AudioSource::clearHandler();
  AudioSink::clearHandler();
  delete audio_fifo;      audio_fifo = 0;
  delete audio_selector;  audio_selector = 0;
  delete up_sampler;      up_sampler = 0;
  delete down_sampler;    down_sampler = 0;
  delete status_timer;    status_timer = 0;
  delete local_timer;     local_timer = 0;
  delete ami;             ami = 0;
  delete usrp;            usrp = 0;
} /* moduleCleanup */


void ModuleAllStar::activateInit(void)
{
  sql_open = squelchIsOpen();
  usrp->setActive(true);
  localActivity();
  checkIdle();
  writeStatus();
} /* activateInit */


void ModuleAllStar::deactivateCleanup(void)
{
  if (local_timer != 0)
  {
    local_timer->setEnable(false);
  }
  pending_dtmf.clear();
  if (disc_on_exit && !disc_all_dtmf.empty())
  {
      // Wird in UsrpLink auch nach setActive(false) noch zu Ende gesendet
    usrp->sendDtmf(disc_all_dtmf + "#");
  }
  usrp->setActive(false);
  audio_fifo->clear();
  writeStatus();
} /* deactivateCleanup */


bool ModuleAllStar::dtmfDigitReceived(char digit, int duration)
{
  return false;
} /* dtmfDigitReceived */


void ModuleAllStar::dtmfCmdReceived(const string& cmd)
{
  if (cmd.empty())        // nur "#" -> Modul beenden
  {
    deactivateMe();
    return;
  }

  localActivity();        // auch Befehle vom Dashboard zählen

    // Alles andere als ASL-Befehl weiterreichen: 355553# -> *355553#
    //   3<node>  verbinden (transceive)    1<node>  trennen
    //   2<node>  nur hören (monitor)       70       Status
    //   1        alle trennen (DISCONNECT_ALL_CMD -> DISCONNECT_ALL_DTMF)
  if (!disc_all_cmd.empty() && (cmd == disc_all_cmd))
  {
      // Kurzbefehl (Standard 1#): alle Verbindungen trennen (ASL ilink,6)
    pending_dtmf = disc_all_dtmf + "#";
  }
  else
  {
    pending_dtmf = (cmd[0] == '*' ? "" : "*") + cmd + "#";
  }
  cout << "AllStar: Befehl " << cmd << " -> ASL\n";
  if (!sql_open)
  {
    usrp->sendDtmf(pending_dtmf);
    pending_dtmf.clear();
  }
} /* dtmfCmdReceived */


void ModuleAllStar::onAmiState(bool connected)
{
  if (connected)
  {
    ami_first = true;     // nächste Abfrage immer protokollieren
    ami_state = "ok";
  }
  else
  {
    cur_links.clear();
    ami_known = false;
    ami_state = "error";
    cout << "AllStar: Connected nodes: unknown" << endl;
  }
  checkIdle();
  writeStatus();
} /* onAmiState */


void ModuleAllStar::onAmiLinks(const AmiClient::LinkMap& links)
{
  bool changed = ami_first;
  ami_first = false;

    // Getrennte Nodes
  for (AmiClient::LinkMap::const_iterator it = cur_links.begin();
       it != cur_links.end(); ++it)
  {
    if (links.find(it->first) == links.end())
    {
      if (it->second.keyed)
      {
        cout << "AllStar: Talker stop on node " << it->first << endl;
        addLastHeard(it->first);
      }
      cout << "AllStar: Node " << it->first << " disconnected" << endl;
      changed = true;
    }
  }

    // Neue Nodes und Tastwechsel
  for (AmiClient::LinkMap::const_iterator it = links.begin();
       it != links.end(); ++it)
  {
    AmiClient::LinkMap::const_iterator old = cur_links.find(it->first);
    bool was_keyed = false;
    if (old == cur_links.end())
    {
      cout << "AllStar: Node " << it->first << " connected"
           << (it->second.mode == 'R' ? " (monitor)" : "") << endl;
      changed = true;
    }
    else
    {
      was_keyed = old->second.keyed;
      if (old->second.mode != it->second.mode)
      {
        changed = true;
      }
    }
    if (it->second.keyed && !was_keyed)
    {
      cout << "AllStar: Talker start on node " << it->first << endl;
    }
    else if (!it->second.keyed && was_keyed)
    {
      cout << "AllStar: Talker stop on node " << it->first << endl;
      addLastHeard(it->first);
    }
  }

  if (changed)
  {
    ostringstream os;
    os << "AllStar: Connected nodes: ";
    if (links.empty())
    {
      os << "none";
    }
    for (AmiClient::LinkMap::const_iterator it = links.begin();
         it != links.end(); ++it)
    {
      if (it != links.begin())
      {
        os << ", ";
      }
      os << it->first;
      if (it->second.mode == 'R')
      {
        os << "(R)";
      }
    }
    cout << os.str() << endl;
  }

  bool status_changed = !ami_known || (cur_links.size() != links.size());
  for (AmiClient::LinkMap::const_iterator it = links.begin();
       !status_changed && it != links.end(); ++it)
  {
    AmiClient::LinkMap::const_iterator o = cur_links.find(it->first);
    status_changed = (o == cur_links.end()) || (o->second.keyed != it->second.keyed)
                     || (o->second.mode != it->second.mode);
  }
  cur_links = links;
  ami_known = true;
  ami_state = "ok";
  checkIdle();
  if (status_changed)
  {
    writeStatus();
  }
} /* onAmiLinks */


/*
 * Wie beim EchoLink-Modul: Der Modul-Timeout (TIMEOUT) läuft nur, wenn die
 * Logik ruhig ist UND keine Verbindung zu einer ASL-Node besteht. Ohne
 * AMI-Daten ist die Verbindungslage unbekannt; dann zählt nur die Logik.
 */
void ModuleAllStar::checkIdle(void)
{
  bool no_links = !ami_known || cur_links.empty();
  setIdle(logicIsIdle() && no_links);
} /* checkIdle */


void ModuleAllStar::logicIdleStateChanged(bool is_idle)
{
  checkIdle();
} /* logicIdleStateChanged */


/*
 * Lokale Aktivität (Rauschsperre auf/zu, Befehl): LOCAL_TIMEOUT neu starten.
 * Audio aus ASL zählt bewusst nicht.
 */
void ModuleAllStar::localActivity(void)
{
  if (local_timer != 0)
  {
    local_timer->setEnable(false);
    local_timer->setEnable(true);
  }
} /* localActivity */


void ModuleAllStar::onLocalTimeout(Timer *t)
{
  if (squelchIsOpen())
  {
    localActivity();      // es spricht gerade jemand lokal
    return;
  }
  cout << "AllStar: Keine lokale Aktivität seit " << (t->timeout() / 1000)
       << " s -> Modul wird beendet" << endl;
  deactivateMe();
} /* onLocalTimeout */


void ModuleAllStar::addLastHeard(const string& node)
{
  for (vector<LhEntry>::iterator it = lastheard.begin(); it != lastheard.end(); ++it)
  {
    if (it->node == node)
    {
      lastheard.erase(it);
      break;
    }
  }
  LhEntry e;
  e.node = node;
  e.ts = static_cast<long>(time(0));
  lastheard.insert(lastheard.begin(), e);
  if (lastheard.size() > 20)
  {
    lastheard.resize(20);
  }
} /* addLastHeard */


void ModuleAllStar::onStatusTimer(Timer *t)
{
  writeStatus();
} /* onStatusTimer */


/*
 * Zustand als JSON für Dashboards, atomar geschrieben (tmp + rename).
 * Wird bei Änderungen und alle 5 s (Lebenszeichen, Feld "ts") geschrieben.
 */
void ModuleAllStar::writeStatus(void)
{
  if (status_file.empty())
  {
    return;
  }
  ostringstream os;
  os << "{\"version\":\"" MODULE_ALLSTAR_VERSION "\""
     << ",\"ts\":" << time(0)
     << ",\"pid\":" << getpid()
     << ",\"own_node\":\"" << own_node << "\""
     << ",\"module_active\":" << (isActive() ? "true" : "false")
     << ",\"ami\":\"" << ami_state << "\""
     << ",\"audio\":" << ((usrp != 0 && usrp->isReceiving()) ? "true" : "false")
     << ",\"links\":";
  if (!ami_known)
  {
    os << "null";
  }
  else
  {
    os << "[";
    for (AmiClient::LinkMap::const_iterator it = cur_links.begin();
         it != cur_links.end(); ++it)
    {
      if (it != cur_links.begin()) os << ",";
      os << "{\"node\":\"" << it->first << "\",\"mode\":\""
         << it->second.mode << "\",\"keyed\":"
         << (it->second.keyed ? "true" : "false") << "}";
    }
    os << "]";
  }
  os << ",\"lastheard\":[";
  for (size_t i = 0; i < lastheard.size(); ++i)
  {
    if (i > 0) os << ",";
    os << "{\"node\":\"" << lastheard[i].node << "\",\"ts\":"
       << lastheard[i].ts << "}";
  }
  os << "]}\n";

  string tmp = status_file + ".tmp";
  FILE *f = fopen(tmp.c_str(), "w");
  if (f == 0)
  {
    return;
  }
  string data = os.str();
  fwrite(data.data(), 1, data.size(), f);
  fclose(f);
  chmod(tmp.c_str(), 0644);
  rename(tmp.c_str(), status_file.c_str());
} /* writeStatus */


void ModuleAllStar::squelchOpen(bool is_open)
{
  sql_open = is_open;
  localActivity();
  if (!is_open && !pending_dtmf.empty())
  {
    usrp->sendDtmf(pending_dtmf);     // erst nach dem Loslassen senden
    pending_dtmf.clear();
  }
} /* squelchOpen */


void ModuleAllStar::allMsgsWritten(void)
{
} /* allMsgsWritten */


void ModuleAllStar::reportState(void)
{
} /* reportState */
