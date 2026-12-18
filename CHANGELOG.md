# Changelog

## 1.2.0 – 2026-12-18
- DTMF-Weiterleitung: Unterbefehle im Modul (z. B. `355553#`) werden als
  `*355553#` per DTMF-Ton an AllStarLink gesendet (verbinden/trennen/Status)

## 1.1.0 – 2026-12-18
- `TX_GAIN` / `RX_GAIN`: getrennte Pegelregelung nur für den AllStar-Weg

## 1.0.0 – 2026-12-18
- Erste Version: USRP-Anbindung an AllStarLink (chan_usrp), Aktivierung per
  DTMF wie EchoLink/Parrot, `MUTE_LOGIC_LINKING` schaltet Reflector-Links stumm
