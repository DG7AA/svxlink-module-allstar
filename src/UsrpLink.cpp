/**
@file   UsrpLink.cpp
@brief  USRP-Protokoll (AllStarLink chan_usrp) als Async AudioSink/AudioSource
@author DG7AA
@date   2026-12-18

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

#include <arpa/inet.h>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <iostream>

#include <AsyncUdpSocket.h>
#include <AsyncTimer.h>

#include "UsrpLink.h"

using namespace std;
using namespace Async;

namespace {
  // Header laut app_rpt/channels/chan_usrp.c (alle Felder Network Byte Order)
  struct UsrpHdr
  {
    char      eye[4];      // "USRP"
    uint32_t  seq;
    uint32_t  memory;
    uint32_t  keyup;
    uint32_t  talkgroup;
    uint32_t  type;        // 0=Voice, 1=DTMF, 2=Text
    uint32_t  mpxid;
    uint32_t  reserved;
  } __attribute__((packed));

  const uint32_t USRP_TYPE_VOICE = 0;
  const int      VOICE_BYTES = UsrpLink::FRAME_SAMPLES * sizeof(int16_t);
};


UsrpLink::UsrpLink(void)
  : m_sock(0), m_rx_timer(0), m_dtmf_timer(0), m_remote_port(0), m_txseq(0), m_tx_cnt(0),
    m_tx_active(false), m_rx_active(false), m_active(false),
    m_tx_gain(1.0f), m_rx_gain(1.0f), m_dtmf_tail_ms(800)
{
} /* UsrpLink::UsrpLink */


UsrpLink::~UsrpLink(void)
{
  delete m_dtmf_timer;
  delete m_rx_timer;
  delete m_sock;
} /* UsrpLink::~UsrpLink */


bool UsrpLink::initialize(const IpAddress& remote_ip, uint16_t remote_port,
                          uint16_t local_port, const IpAddress& bind_ip,
                          int rx_timeout_ms)
{
  m_remote_ip = remote_ip;
  m_remote_port = remote_port;

  m_sock = new UdpSocket(local_port, bind_ip);
  if (!m_sock->initOk())
  {
    cerr << "*** ERROR: UsrpLink: Kann UDP-Port " << local_port
         << " nicht binden\n";
    return false;
  }
  m_sock->dataReceived.connect(mem_fun(*this, &UsrpLink::onDataReceived));

  m_rx_timer = new Timer(rx_timeout_ms, Timer::TYPE_ONESHOT, false);
  m_rx_timer->expired.connect(mem_fun(*this, &UsrpLink::onRxTimeout));

  m_dtmf_timer = new Timer(20, Timer::TYPE_PERIODIC, false);
  m_dtmf_timer->expired.connect(mem_fun(*this, &UsrpLink::onDtmfTick));

  return true;
} /* UsrpLink::initialize */


void UsrpLink::setGains(float tx_gain_db, float rx_gain_db)
{
  m_tx_gain = powf(10.0f, tx_gain_db / 20.0f);
  m_rx_gain = powf(10.0f, rx_gain_db / 20.0f);
} /* UsrpLink::setGains */


void UsrpLink::setActive(bool active)
{
  if (active == m_active)
  {
    return;
  }
  if (!active)
  {
      // Laufende DTMF-Folge (z.B. "alle trennen") wird noch zu Ende gesendet
    flushSamples();   // ggf. offenen TX zu ASL sauber beenden
    rxEnd();          // ggf. laufenden RX von ASL beenden
  }
  m_active = active;
} /* UsrpLink::setActive */


int UsrpLink::writeSamples(const float *samples, int count)
{
  if (!m_active || isDtmfBusy())
  {
    return count;     // verwerfen (inaktiv oder DTMF läuft)
  }

  for (int i=0; i<count; ++i)
  {
    float s = samples[i] * m_tx_gain;
    if (s > 1.0f) s = 1.0f;
    else if (s < -1.0f) s = -1.0f;
    m_tx_buf[m_tx_cnt++] = static_cast<int16_t>(s * 32767.0f);
    if (m_tx_cnt == FRAME_SAMPLES)
    {
      sendFrame(m_tx_buf, FRAME_SAMPLES, true);
      m_tx_cnt = 0;
      m_tx_active = true;
    }
  }
  return count;
} /* UsrpLink::writeSamples */


void UsrpLink::flushSamples(void)
{
  if (m_active && (m_tx_cnt > 0))
  {
    memset(m_tx_buf + m_tx_cnt, 0, (FRAME_SAMPLES - m_tx_cnt) * sizeof(int16_t));
    sendFrame(m_tx_buf, FRAME_SAMPLES, true);
    m_tx_active = true;
  }
  m_tx_cnt = 0;

  if (m_tx_active)
  {
    sendFrame(0, 0, false);    // Unkey-Paket (nur Header)
    m_tx_active = false;
  }
  sourceAllSamplesFlushed();
} /* UsrpLink::flushSamples */


void UsrpLink::sendFrame(const int16_t *pcm, int count, bool keyup)
{
  char buf[sizeof(UsrpHdr) + VOICE_BYTES];
  UsrpHdr hdr;
  memset(&hdr, 0, sizeof(hdr));
  memcpy(hdr.eye, "USRP", 4);
  hdr.seq = htonl(m_txseq++);
  hdr.keyup = htonl(keyup ? 1 : 0);
  hdr.type = htonl(USRP_TYPE_VOICE);
  memcpy(buf, &hdr, sizeof(hdr));

  int len = sizeof(hdr);
  if (count > 0)
  {
    // chan_usrp erwartet slin = native Byte Order (x86/ARM: little endian)
    memcpy(buf + sizeof(hdr), pcm, count * sizeof(int16_t));
    len += count * sizeof(int16_t);
  }
  m_sock->write(m_remote_ip, m_remote_port, buf, len);
} /* UsrpLink::sendFrame */


void UsrpLink::onDataReceived(const IpAddress& ip, uint16_t port,
                              void *buf, int count)
{
  if ((count < static_cast<int>(sizeof(UsrpHdr))) ||
      (memcmp(buf, "USRP", 4) != 0))
  {
    return;
  }

  UsrpHdr hdr;
  memcpy(&hdr, buf, sizeof(hdr));
  if (ntohl(hdr.type) != USRP_TYPE_VOICE)
  {
    return;
  }

  if (!m_active)
  {
    return;           // Modul nicht aktiv -> ASL-Audio verwerfen
  }

  int datalen = count - sizeof(UsrpHdr);
  bool keyup = (ntohl(hdr.keyup) != 0);

  if (keyup && (datalen == VOICE_BYTES))
  {
    const int16_t *pcm = reinterpret_cast<const int16_t *>(
        reinterpret_cast<const char *>(buf) + sizeof(UsrpHdr));
    float samples[FRAME_SAMPLES];
    for (int i=0; i<FRAME_SAMPLES; ++i)
    {
      samples[i] = static_cast<float>(pcm[i]) / 32768.0f * m_rx_gain;
      if (samples[i] > 1.0f) samples[i] = 1.0f;
      else if (samples[i] < -1.0f) samples[i] = -1.0f;
    }
    if (!m_rx_active)
    {
      gettimeofday(&m_rx_start, 0);
      cout << "AllStar: Audio start" << endl;
      m_rx_active = true;
      rxStateChanged(true);
    }
    m_rx_active = true;
    m_rx_timer->setEnable(true);
    m_rx_timer->reset();

    int written = 0;
    while (written < FRAME_SAMPLES)
    {
      int ret = sinkWriteSamples(samples + written, FRAME_SAMPLES - written);
      if (ret <= 0)
      {
        break;        // Senke voll -> Rest verwerfen
      }
      written += ret;
    }
  }
  else if (!keyup)
  {
    rxEnd();
  }
} /* UsrpLink::onDataReceived */


void UsrpLink::rxEnd(void)
{
  if (m_rx_active)
  {
    m_rx_active = false;
    m_rx_timer->setEnable(false);
    struct timeval now;
    gettimeofday(&now, 0);
    double dur = (now.tv_sec - m_rx_start.tv_sec) +
                 (now.tv_usec - m_rx_start.tv_usec) / 1e6;
    char durbuf[32];
    snprintf(durbuf, sizeof(durbuf), "%.1f", dur);
    cout << "AllStar: Audio stop (" << durbuf << " s)" << endl;
    sinkFlushSamples();
    rxStateChanged(false);
  }
} /* UsrpLink::rxEnd */


void UsrpLink::onRxTimeout(Timer *t)
{
  rxEnd();
} /* UsrpLink::onRxTimeout */


void UsrpLink::sendDtmf(const string& digits)
{
  static const char *keys = "123A456B789C*0#D";
  static const float row[4] = { 697.0f, 770.0f, 852.0f, 941.0f };
  static const float col[4] = { 1209.0f, 1336.0f, 1477.0f, 1633.0f };
  const int RATE = 8000;
  const int TONE = RATE * 100 / 1000;    // 100 ms Ton
  const int GAP  = RATE * 60 / 1000;     // 60 ms Pause
  const float AMP = 0.3f * 32767.0f;

  if (!m_active)
  {
    return;
  }

  for (int i=0; i<3*FRAME_SAMPLES; ++i) m_dtmf_q.push_back(0);   // Vorlauf
  for (size_t d=0; d<digits.size(); ++d)
  {
    const char *k = strchr(keys, toupper(digits[d]));
    if ((k == 0) || (*k == 0))
    {
      continue;
    }
    int idx = k - keys;
    float f1 = row[idx / 4];
    float f2 = col[idx % 4];
    for (int n=0; n<TONE; ++n)
    {
      float t = static_cast<float>(n) / RATE;
      float v = AMP * (sinf(2.0f * M_PI * f1 * t) + sinf(2.0f * M_PI * f2 * t));
      m_dtmf_q.push_back(static_cast<int16_t>(v));
    }
    for (int n=0; n<GAP; ++n) m_dtmf_q.push_back(0);
  }
    // Nachlauf: ASL schaltet nach DTMF das Audio kurz stumm. Endet die
    // Aussendung in dieser Phase, erkennt chan_usrp das Empfangsende nicht
    // (RX bleibt "an", ASL sendet nicht mehr). Daher einen ausreichend langen
    // Nachlauf mit sehr leisem Rauschen (ca. -66 dBFS) in derselben Aussendung.
  int tail = RATE * m_dtmf_tail_ms / 1000;
  unsigned int lfsr = 0xACE1u;
  for (int i=0; i<tail; ++i)
  {
    lfsr = (lfsr >> 1) ^ (-(lfsr & 1u) & 0xB400u);
    m_dtmf_q.push_back(static_cast<int16_t>((lfsr & 3) - 1));   // -1..2
  }

  cout << "AllStar: sende DTMF \"" << digits << "\" an ASL\n";
  m_dtmf_timer->setEnable(true);
} /* UsrpLink::sendDtmf */


void UsrpLink::onDtmfTick(Timer *t)
{
  if (m_dtmf_q.empty())
  {
    m_dtmf_timer->setEnable(false);
    sendFrame(0, 0, false);         // Unkey
    return;
  }
  int16_t frame[FRAME_SAMPLES];
  for (int i=0; i<FRAME_SAMPLES; ++i)
  {
    if (m_dtmf_q.empty())
    {
      frame[i] = 0;
    }
    else
    {
      frame[i] = m_dtmf_q.front();
      m_dtmf_q.pop_front();
    }
  }
  sendFrame(frame, FRAME_SAMPLES, true);
} /* UsrpLink::onDtmfTick */
