/**
@file   ModuleAllStar.h
@brief  SvxLink-Modul: Verbindung zu AllStarLink über chan_usrp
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

#ifndef MODULE_ALLSTAR_INCLUDED
#define MODULE_ALLSTAR_INCLUDED

#include <string>
#include <vector>

#include <Module.h>
#include <version/SVXLINK.h>

namespace Async
{
  class Timer;
  class AudioSelector;
  class AudioFifo;
  class AudioDecimator;
  class AudioInterpolator;
};

class UsrpLink;

#include "AmiClient.h"

class ModuleAllStar : public Module
{
  public:
    ModuleAllStar(void *dl_handle, Logic *logic, const std::string& cfg_name);
    ~ModuleAllStar(void);
    const char *compiledForVersion(void) const { return SVXLINK_APP_VERSION; }

  private:
    UsrpLink                  *usrp;
    Async::AudioSelector      *audio_selector;
    Async::AudioFifo          *audio_fifo;
    Async::AudioDecimator     *down_sampler;
    Async::AudioInterpolator  *up_sampler;
    std::string               pending_dtmf;
    bool                      sql_open;
    std::string               disc_all_cmd;
    std::string               disc_all_dtmf;
    bool                      disc_on_exit;
    Async::Timer              *local_timer;
    AmiClient                 *ami;
    AmiClient::LinkMap        cur_links;
    bool                      ami_first;

    void onAmiLinks(const AmiClient::LinkMap& links);
    void onAmiState(bool connected);
    bool                      ami_known;
    void checkIdle(void);
    void localActivity(void);
    void onLocalTimeout(Async::Timer *t);

    // Statusdatei für Dashboards
    std::string               status_file;
    std::string               own_node;
    std::string               ami_state;      // off | connecting | ok | error
    Async::Timer              *status_timer;
    struct LhEntry { std::string node; long ts; };
    std::vector<LhEntry>      lastheard;
    void writeStatus(void);
    void onStatusTimer(Async::Timer *t);
    void addLastHeard(const std::string& node);
    void logicIdleStateChanged(bool is_idle);

    void moduleCleanup(void);
    bool initialize(void);
    void activateInit(void);
    void deactivateCleanup(void);
    bool dtmfDigitReceived(char digit, int duration);
    void dtmfCmdReceived(const std::string& cmd);
    void squelchOpen(bool is_open);
    void allMsgsWritten(void);
    void reportState(void);
};

#endif /* MODULE_ALLSTAR_INCLUDED */
