# SvxLink ModuleAllStar

SvxLink-Modul, das ein SvxLink-Relais oder einen Hotspot mit **AllStarLink (ASL3)** verbindet.
Es arbeitet wie das EchoLink- oder Parrot-Modul: Per DTMF wird es aktiviert und wieder beendet.
Solange es aktiv ist, schaltet `MUTE_LOGIC_LINKING=1` die Logik-Links stumm, zum Beispiel die Verbindung zum SvxReflector.

```
 Funkgerät ──► SvxLink (RepeaterLogic) ──► ModuleAllStar ══ USRP/UDP ══► ASL3 (chan_usrp) ──► AllStarLink-Netz
                    │                                   8 kHz, 20 ms
                    └── ReflectorLogic (stumm, solange das Modul aktiv ist)
```

## Funktionen

- Direkte Anbindung an den ASL3-Kanaltreiber `chan_usrp`, ohne Brückensoftware und ohne Audio-Loopback
- Aktivierung per DTMF (Standard `88#`), Beenden mit `#` oder automatisch nach `TIMEOUT` bzw. `LOCAL_TIMEOUT`; dabei werden alle ASL-Verbindungen getrennt
- Reflector bzw. Logik-Links sind stumm, solange das Modul aktiv ist (`MUTE_LOGIC_LINKING`)
- ASL-Befehle vom Funkgerät aus: Verbinden, Trennen, Mithören und Status per DTMF
- Getrennte Pegelregelung nur für den AllStar-Weg (`TX_GAIN`, `RX_GAIN`)
- Im inaktiven Zustand wird Audio von ASL verworfen und nichts an ASL gesendet
- Log-Zeilen für Dashboards: Sprechaktivität, verbundene Nodes und wer gerade spricht
  (Linkstatus optional über das Asterisk Manager Interface)

## Bedienung

| DTMF | Funktion |
|---|---|
| `88#` | Modul aktivieren |
| `3<Node>#` | Mit Node verbinden (transceive), z. B. `355553#` für den Parrot 55553 |
| `2<Node>#` | Node nur mithören (monitor) |
| `1<Node>#` | Node trennen |
| `1#` | **alle** Verbindungen trennen (setzt `76 = ilink,6` in ASL voraus) |
| `70#` | Systemstatus ansagen |
| `#` | Modul beenden und alle Verbindungen trennen (`DISCONNECT_ON_EXIT`, braucht ebenfalls `76 = ilink,6`) |

Die Ziffern werden erst nach dem Loslassen der Sendetaste als DTMF-Folge `*<Ziffern>#` an ASL gesendet.
ASL wertet sie aus wie die Eingaben eines eigenen Funkgeräts.

## Voraussetzungen

- **SvxLink** in einer aktuellen Version (getestet mit 1.9.99.36 und 26.05.2 / 1.10.2)
- **AllStarLink 3** mit eigener Node-Nummer. ASL3 läuft nur unter Debian 12/13 auf x86_64 oder arm64. Für Ubuntu-Hosts liegt unter [`asl3/`](asl3/) ein Docker-Setup bei.
- Eine UDP-Verbindung zwischen beiden Rechnern, zum Beispiel über ein VPN. USRP ist unverschlüsselt und hat keine Authentifizierung, deshalb gehört es nicht ins offene Internet.

## Installation (SvxLink-Seite)

Das Modul muss gegen **genau die installierte SvxLink-Version** gebaut werden, sonst verweigert SvxLink das Laden.
Das Build-Skript erkennt die Version selbst (über `svxlink --version`), holt den passenden Quellstand, baut das Modul und installiert es:

```bash
git clone https://github.com/<user>/svxlink-module-allstar.git
cd svxlink-module-allstar
./scripts/build.sh
```

Danach:

1. Das Modul in der Logik eintragen (`/etc/svxlink/svxlink.conf`):
   ```ini
   [RepeaterLogic]
   MODULES=ModuleHelp,ModuleParrot,ModuleEchoLink,ModuleAllStar
   ```
2. In `/etc/svxlink/svxlink.d/ModuleAllStar.conf` `ASL_HOST` und `BIND_ADDR` setzen.
3. `sudo systemctl restart svxlink`

Im Log muss Folgendes erscheinen:
```
Module AllStar v1.6.0 starting...
AllStar USRP: sende an <ASL-Server-IP>:32001, lausche auf 0.0.0.0:34001, TX_GAIN 0 dB, RX_GAIN 0 dB
```

Optionen des Build-Skripts:

| Aufruf | Wirkung |
|---|---|
| `./scripts/build.sh --no-install` | nur bauen |
| `SVXLINK_REF=26.05.2 ./scripts/build.sh` | SvxLink-Tag oder -Commit manuell vorgeben |
| `WORK_DIR=/pfad ./scripts/build.sh` | anderes Arbeitsverzeichnis (Standard `~/.cache/svxlink-module-allstar`) |

### Manuell bauen

```bash
cd <svxlink-quellbaum>/src/svxlink/modules
cp -r <repo>/src allstar
echo 'add_subdirectory(allstar)' >> CMakeLists.txt
mkdir -p ../../../build && cd ../../../build
cmake ../src -DUSE_QT=OFF -DCMAKE_INSTALL_PREFIX=/usr -DSYSCONF_INSTALL_DIR=/etc -DLOCAL_STATE_DIR=/var
make ModuleAllStar
```

## Konfiguration

`/etc/svxlink/svxlink.d/ModuleAllStar.conf`:

| Parameter | Standard | Bedeutung |
|---|---|---|
| `ID` | `88` | DTMF-Kennung des Moduls |
| `TIMEOUT` | `120` | Sekunden ohne Aktivität **und ohne ASL-Verbindung**, bis sich das Modul beendet (wie EchoLink; ohne AMI zählt nur die Aktivität) |
| `MUTE_LOGIC_LINKING` | `1` | Logik-Links stumm, solange das Modul aktiv ist |
| `ASL_HOST` | `127.0.0.1` | IP-Adresse des ASL3-Servers |
| `ASL_PORT` | `32001` | Port, auf dem Asterisk lauscht (MYPORT) |
| `LISTEN_PORT` | `34001` | Port, auf dem das Modul lauscht (HISPORT) |
| `BIND_ADDR` | `127.0.0.1` | lokale Bind-Adresse; `0.0.0.0`, wenn ASL auf einem anderen Rechner läuft |
| `RX_TIMEOUT` | `300` | ms ohne ASL-Audio, bis die Übertragung als beendet gilt |
| `PREBUF_MS` | `60` | Jitterpuffer Richtung Sender in ms |
| `TX_GAIN` | `0` | Pegel SvxLink → AllStar in dB |
| `RX_GAIN` | `0` | Pegel AllStar → SvxLink in dB |
| `DISCONNECT_ALL_CMD` | `1` | Kurzbefehl im Modul zum Trennen aller Verbindungen |
| `DISCONNECT_ALL_DTMF` | `*76` | Folge, die dafür an ASL gesendet wird |
| `DISCONNECT_ON_EXIT` | `1` | Beim Beenden des Moduls (`#`, Timeout) alle Verbindungen trennen |
| `LOCAL_TIMEOUT` | `600` | Sekunden ohne lokale Aktivität (Rauschsperre, Befehle), bis getrennt und das Modul beendet wird – auch wenn aus ASL gesprochen wird. `0` = aus |
| `ASL_NODE` | – | eigene ASL-Nodenummer (für die AMI-Abfrage) |
| `AMI_HOST` | `ASL_HOST` | Asterisk Manager Interface des ASL-Servers |
| `AMI_PORT` | `5038` | AMI-Port |
| `AMI_USER` / `AMI_SECRET` | – | AMI-Zugang; leer = keine Abfrage |
| `AMI_POLL_MS` | `1000` | Abfrageintervall in ms |
| `STATUS_FILE` | `/dev/shm/svxlink_allstar.json` | Zustand als JSON für Dashboards; leer = aus |
| `DTMF_TAIL_MS` | `800` | stiller Nachlauf nach DTMF-Befehlen in ms, damit ASL das Ende der Aussendung erkennt |

Die Modul-ID darf nicht mit anderen DTMF-Befehlen der Logik kollidieren, zum Beispiel mit `LINKS`-Befehlen oder Makros, die mit `88` beginnen.

## ASL3-Seite

Im Node-Abschnitt von `/etc/asterisk/rpt.conf` (siehe [`asl3/rpt.conf.node-example`](asl3/rpt.conf.node-example)):

```ini
[<Nodenummer>](node-main)
rxchannel = USRP/<IP SvxLink-Host>:34001:32001
duplex = 0
hangtime = 0
althangtime = 0
holdofftelem = 1
telemdefault = 2
nounkeyct = 1
totime = 600000
```

Für `1#` (alle trennen) im Abschnitt `[functions]` von `rpt.conf` ergänzen:

```ini
[functions](functions-main)
76 = ilink,6
```

In `/etc/asterisk/modules.conf` kommt `load = chan_usrp.so` hinzu. Die USB-Audio-Treiber lassen sich deaktivieren, siehe [`asl3/modules.conf.snippet`](asl3/modules.conf.snippet).

Zu den Einstellungen:

- **`duplex = 0`** ist wichtig. Mit Full-Duplex würde ASL das Relais-Audio als Echo zurückschicken. Das Wiederholen erledigt SvxLink.
- **Kein `linktolink = yes`** setzen: Das hebt den Empfangsvorrang bei Halbduplex auf, und ASL bleibt nach DTMF-Befehlen in einem hängenden Zustand.
- **`telemdefault = 2`** schaltet die ASL-Ansagen (z. B. „connected to …“) nur kurz nach einem DTMF-Befehl ein.

Ports: UDP 32001 muss auf dem ASL-Server vom SvxLink-Host aus erreichbar sein, UDP 34001 auf dem SvxLink-Host vom ASL-Server aus. UDP 4569 (IAX) muss für das AllStarLink-Netz öffentlich offen sein.

### ASL3 im Docker-Container (z. B. auf Ubuntu)

```bash
cd asl3
mkdir -p etc-asterisk
docker compose build
docker run --rm asl3 tar -C /etc/asterisk -c . | tar -C etc-asterisk -x   # Standardkonfiguration
docker compose up -d
docker exec -it asl3 asl-menu        # Node, Rufzeichen, Passwort; "Half-duplex, no telemetry"
```

Danach in `etc-asterisk/rpt.conf` und `etc-asterisk/modules.conf` die Anpassungen von oben vornehmen und mit `docker restart asl3` neu starten.
Den Punkt „Restart Asterisk“ in `asl-menu` nicht verwenden: Im Container gibt es kein systemd.

Kontrolle:
```bash
docker exec asl3 asterisk -rx "module show like usrp"
docker exec asl3 asterisk -rx "rpt localnodes"
docker exec asl3 asterisk -rx "rpt show registrations"
```

## Ansagen

Für den Modulnamen beim Aktivieren/Beenden wird die Sounddatei `Core/allstar`
der eingestellten Sprache abgespielt, z. B. `/usr/share/svxlink/sounds/de_DE/Core/allstar.wav`
(16 kHz, mono, 16 Bit). Fehlt sie, wird „A S L“ buchstabiert. SvxLink selbst nennt den Namen
eines aktiven Moduls bei manchen Ansagen über `AllStar/name` – dafür einen Link anlegen:

```bash
cd /usr/share/svxlink/sounds/de_DE
sudo mkdir -p AllStar && sudo ln -sf ../Core/allstar.wav AllStar/name.wav
```

## Log-Zeilen

Das Modul schreibt in das SvxLink-Log (z. B. `/var/log/svxlink`):

```
AllStar: Befehl 355553 -> ASL
AllStar: sende DTMF "*355553#" an ASL
AllStar: Audio start
AllStar: Audio stop (12.4 s)
```

Mit AMI-Zugang (`ASL_NODE`, `AMI_USER`, `AMI_SECRET`) zusätzlich:

```
AllStar: AMI verbunden mit 10.0.0.1:5038 (Node 12345)
AllStar: Node 50015 connected
AllStar: Connected nodes: 50015, 55553(R)
AllStar: Talker start on node 50015
AllStar: Talker stop on node 50015
AllStar: Node 50015 disconnected
```

`(R)` kennzeichnet reine Mithör-Verbindungen. Nach einem Start oder Verbindungsverlust
steht `Connected nodes: unknown`, bis die erste Abfrage beantwortet ist.

### Statusdatei

Zusätzlich schreibt das Modul seinen Zustand nach `STATUS_FILE` (bei jeder Änderung und alle 5 s):

```json
{"version":"1.6.0","ts":1797757693,"pid":699,"own_node":"12345","module_active":true,
 "ami":"ok","audio":false,
 "links":[{"node":"50015","mode":"T","keyed":false},{"node":"55553","mode":"R","keyed":false}],
 "lastheard":[{"node":"50015","ts":1797757692}]}
```

`links` ist `null`, solange keine AMI-Daten vorliegen. Ist `ts` älter als einige Sekunden, läuft SvxLink nicht.

### AMI-Zugang in ASL3

In `/etc/asterisk/manager.conf` einen eigenen Benutzer mit Lesezugriff anlegen:

```ini
[general]
enabled = yes
port = 5038
bindaddr = 0.0.0.0

[svxlink]
secret = EIN-LANGES-PASSWORT
deny = 0.0.0.0/0.0.0.0
permit = <IP SvxLink-Host>/255.255.255.255
read = call
```

Danach `asterisk -rx "manager reload"`. Port 5038 nur im VPN bzw. für den SvxLink-Host freigeben.

## Test

1. Am Funkgerät `88#` geben. Die Ansage lautet „activating A-S-L“.
2. Mit `355553#` den Parrot 55553 verbinden. Er spielt die Aufnahme zurück und bewertet den Pegel.
3. Meldet der Parrot „too high“ oder „too low“, `TX_GAIN` in Schritten von 2 dB anpassen.
4. Mit `155553#` trennen und mit `#` das Modul beenden.

Zur Fehlersuche auf dem SvxLink-Host:
```bash
sudo tcpdump -ni any udp port 32001 or udp port 34001
```
Sprach-Pakete sind 352 Byte groß (32 Byte Header + 160 Samples). Das Ende einer Übertragung markiert ein Paket mit 32 Byte (nur Header, keyup = 0).

## Technik

- Das USRP-Protokoll ist in `UsrpLink.cpp` umgesetzt (Header wie in `app_rpt/channels/chan_usrp.c`).
- Die Abtastrate wird mit den SvxLink-Filtern zwischen 16 kHz (intern) und 8 kHz (USRP) umgesetzt.
- ASL tastet bei eingehenden Sprach-Rahmen und gibt wieder frei, wenn keine Rahmen mehr kommen oder ein Unkey-Paket eintrifft. Richtung SvxLink schließt das Modul nach `RX_TIMEOUT` oder beim Unkey-Paket von ASL.
- DTMF-Befehle werden als echte DTMF-Töne erzeugt. `chan_usrp` dekodiert sie, und `app_rpt` führt sie über den Abschnitt `[functions]` aus.

## Lizenz

GNU General Public License v2 oder später, siehe [LICENSE](LICENSE).
`multirate_filter_coeff.h` stammt aus [SvxLink](https://github.com/sm0svx/svxlink) (© Tobias Blomberg / SM0SVX, GPL).
