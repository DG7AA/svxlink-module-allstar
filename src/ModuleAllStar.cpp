/**
@file   ModuleAllStar.cpp
@brief  SvxLink-Modul: Verbindung zu AllStarLink über chan_usrp
@author DG7AA
@date   2026-12-18

Aktivierung per DTMF "<ID>#" (z.B. 88#), Deaktivierung mit "#".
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
    sql_open(false)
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
  cfg().getValue(cfgName(), "ASL_HOST", asl_host);
  cfg().getValue(cfgName(), "ASL_PORT", asl_port);
  cfg().getValue(cfgName(), "LISTEN_PORT", listen_port);
  cfg().getValue(cfgName(), "BIND_ADDR", bind_addr);
  cfg().getValue(cfgName(), "RX_TIMEOUT", rx_timeout);
  cfg().getValue(cfgName(), "PREBUF_MS", prebuf_ms);
  cfg().getValue(cfgName(), "TX_GAIN", tx_gain);
  cfg().getValue(cfgName(), "RX_GAIN", rx_gain);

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
  delete usrp;            usrp = 0;
} /* moduleCleanup */


void ModuleAllStar::activateInit(void)
{
  usrp->setActive(true);
} /* activateInit */


void ModuleAllStar::deactivateCleanup(void)
{
  pending_dtmf.clear();
  usrp->setActive(false);
  audio_fifo->clear();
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

    // Alles andere als ASL-Befehl weiterreichen: 355553# -> *355553#
    //   3<node>  verbinden (transceive)    1<node>  trennen
    //   2<node>  nur hören (monitor)       70       Status
  pending_dtmf = (cmd[0] == '*' ? "" : "*") + cmd + "#";
  cout << "AllStar: Befehl " << cmd << " -> ASL\n";
  if (!sql_open)
  {
    usrp->sendDtmf(pending_dtmf);
    pending_dtmf.clear();
  }
} /* dtmfCmdReceived */


void ModuleAllStar::squelchOpen(bool is_open)
{
  sql_open = is_open;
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
