/**
@file   UsrpLink.h
@brief  USRP-Protokoll (AllStarLink chan_usrp) als Async AudioSink/AudioSource
@author DG7AA
@date   2026-12-18

Audio-Format beidseitig: float, 8000 Hz, mono.
  AudioSink   : Audio von SvxLink (RX) -> ASL
  AudioSource : Audio von ASL -> SvxLink (TX)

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

#ifndef USRP_LINK_INCLUDED
#define USRP_LINK_INCLUDED

#include <stdint.h>
#include <deque>
#include <sys/time.h>
#include <string>
#include <sigc++/sigc++.h>

#include <AsyncAudioSink.h>
#include <AsyncAudioSource.h>
#include <AsyncIpAddress.h>

namespace Async
{
  class UdpSocket;
  class Timer;
};

class UsrpLink
  : public Async::AudioSink, public Async::AudioSource, public sigc::trackable
{
  public:
    static const int FRAME_SAMPLES = 160;    // 20 ms @ 8 kHz

    UsrpLink(void);
    ~UsrpLink(void);

    bool initialize(const Async::IpAddress& remote_ip, uint16_t remote_port,
                    uint16_t local_port, const Async::IpAddress& bind_ip,
                    int rx_timeout_ms);

    /// Nur im aktiven Zustand wird Audio in beide Richtungen durchgereicht
    void setActive(bool active);

    /// Pegel in dB: tx = SvxLink -> ASL, rx = ASL -> SvxLink
    void setGains(float tx_gain_db, float rx_gain_db);
    bool isActive(void) const { return m_active; }
    bool isReceiving(void) const { return m_rx_active; }

    /// Audio von ASL beginnt (true) / endet (false)
    sigc::signal<void(bool)> rxStateChanged;

    /// DTMF-Ziffern als Töne an ASL senden (z.B. "*355553#")
    void sendDtmf(const std::string& digits);
    void setDtmfTail(int ms) { m_dtmf_tail_ms = ms; }
    bool isDtmfBusy(void) const { return !m_dtmf_q.empty(); }

    // AudioSink (SvxLink -> ASL)
    virtual int writeSamples(const float *samples, int count);
    virtual void flushSamples(void);

    // AudioSource (ASL -> SvxLink)
    virtual void resumeOutput(void) {}
    virtual void allSamplesFlushed(void) {}

  private:
    Async::UdpSocket  *m_sock;
    Async::Timer      *m_rx_timer;
    Async::Timer      *m_dtmf_timer;
    std::deque<int16_t> m_dtmf_q;
    Async::IpAddress  m_remote_ip;
    uint16_t          m_remote_port;
    uint32_t          m_txseq;
    int16_t           m_tx_buf[FRAME_SAMPLES];
    int               m_tx_cnt;
    bool              m_tx_active;
    bool              m_rx_active;
    bool              m_active;
    float             m_tx_gain;
    float             m_rx_gain;
    int               m_dtmf_tail_ms;
    struct timeval    m_rx_start;

    void sendFrame(const int16_t *pcm, int count, bool keyup);
    void onDataReceived(const Async::IpAddress& ip, uint16_t port,
                        void *buf, int count);
    void rxEnd(void);
    void onRxTimeout(Async::Timer *t);
    void onDtmfTick(Async::Timer *t);

    UsrpLink(const UsrpLink&);
    UsrpLink& operator=(const UsrpLink&);
};

#endif /* USRP_LINK_INCLUDED */
