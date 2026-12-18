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
- Aktivierung per DTMF (Standard `88#`), Beenden mit `#` oder automatisch nach `TIMEOUT`
- Reflector bzw. Logik-Links sind stumm, solange das Modul aktiv ist (`MUTE_LOGIC_LINKING`)
- ASL-Befehle vom Funkgerät aus: Verbinden, Trennen, Mithören und Status per DTMF
- Getrennte Pegelregelung nur für den AllStar-Weg (`TX_GAIN`, `RX_GAIN`)
- Im inaktiven Zustand wird Audio von ASL verworfen und nichts an ASL gesendet

## Bedienung

| DTMF | Funktion |
|---|---|
| `88#` | Modul aktivieren |
| `3<Node>#` | Mit Node verbinden (transceive), z. B. `355553#` für den Parrot 55553 |
| `2<Node>#` | Node nur mithören (monitor) |
| `1<Node>#` | Node trennen |
| `70#` | Systemstatus ansagen |
| `#` | Modul beenden |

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
git clone https://github.com/DG7AA/svxlink-module-allstar.git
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
Module AllStar v1.2.0 starting...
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
| `TIMEOUT` | `600` | Sekunden ohne Aktivität, bis sich das Modul beendet |
| `MUTE_LOGIC_LINKING` | `1` | Logik-Links stumm, solange das Modul aktiv ist |
| `ASL_HOST` | `127.0.0.1` | IP-Adresse des ASL3-Servers |
| `ASL_PORT` | `32001` | Port, auf dem Asterisk lauscht (MYPORT) |
| `LISTEN_PORT` | `34001` | Port, auf dem das Modul lauscht (HISPORT) |
| `BIND_ADDR` | `127.0.0.1` | lokale Bind-Adresse; `0.0.0.0`, wenn ASL auf einem anderen Rechner läuft |
| `RX_TIMEOUT` | `300` | ms ohne ASL-Audio, bis die Übertragung als beendet gilt |
| `PREBUF_MS` | `60` | Jitterpuffer Richtung Sender in ms |
| `TX_GAIN` | `0` | Pegel SvxLink → AllStar in dB |
| `RX_GAIN` | `0` | Pegel AllStar → SvxLink in dB |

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
linktolink = yes
```

In `/etc/asterisk/modules.conf` kommt `load = chan_usrp.so` hinzu. Die USB-Audio-Treiber lassen sich deaktivieren, siehe [`asl3/modules.conf.snippet`](asl3/modules.conf.snippet).

Zu den Einstellungen:

- **`duplex = 0`** ist wichtig. Mit Full-Duplex würde ASL das Relais-Audio als Echo zurückschicken. Das Wiederholen erledigt SvxLink.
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
