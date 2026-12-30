# New York Race Revived

*[Read in English](README.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![Una gara nel centro commerciale](docs/screenshot.png)

**New York Race** (Kalisto, 2001), le corse in taxi volante ispirate al film *Il quinto elemento*, ora funziona su
Windows 10 e 11 da una cartella, a qualsiasi risoluzione e con un controller Xbox. Menu in italiano, inglese, francese,
tedesco, spagnolo e portoghese.

Il programma originale resta invariato: questo progetto gli dà una `d3d8.dll`, che Windows carica dalla cartella del
gioco, e un piccolo programma d'avvio per scegliere la lingua.

## Giocare

1. Scarica `New-York-Race-Revived.zip` dalla pagina [Releases](../../releases) ed estrailo.
2. Avvia `NewYorkRace\NYRaceRevived.exe`, scegli la lingua e premi il pulsante per giocare.

Nessuna installazione, nessun CD, nessun diritto di amministratore. Salvataggi, impostazioni e log restano nella
cartella del gioco.

| Azione | Tastiera | Controller Xbox |
| --- | --- | --- |
| Sterza | frecce sinistra e destra | levetta sinistra o croce direzionale |
| Accelera | S | A o RT |
| Frena | X | B o LT |
| Sali, scendi | freccia giù, freccia su | levetta sinistra o croce direzionale |
| Scivola a sinistra, a destra | A, D | LB, RB o levetta destra |
| Scivola in alto, in basso | W, Z | levetta destra |
| Usa il bonus | Spazio | X |
| Cambia visuale, guarda indietro | Tab, C | Y, clic della levetta destra |
| Clacson | J | |
| Conferma, annulla nei menu | Invio, Esc | A, B |
| Pausa | Esc | Start |

I tasti si cambiano nel gioco (Opzioni, Comandi), i pulsanti del controller in `NYRaceRevived.ini`. Il controller si può
collegare in qualsiasi momento. Spazio, Invio o Esc salta un filmato.

## Cosa sistema

- **Si avvia.** Su Windows di oggi il gioco si ferma a "DirectX 8 failed to initialize". Ora il suo Direct3D 8 è
  realizzato con Direct3D 9.
- **Qualsiasi risoluzione.** L'immagine ha la misura e la forma del monitor, anche largo, senza cambiare la modalità
  dello schermo. Le scritte hanno la stessa grandezza su ogni schermo; su quelli larghi il taxi del menu principale, che
  non ha i lati, resta al centro.
- **Immagine.** Antialiasing e filtro anisotropico.
- **Filmati.** Si vedono di nuovo: Windows non ha più il loro codec (Indeo 5), che qui è insieme al gioco.
- **Controller.** I controller Xbox funzionano nei menu e in gara.
- **Salvataggi.** Il gioco non salvava se mancava la sua cartella `Save`; ora viene creata all'avvio.

Le gare fra più PC (menu *Multigiocatore*) non sono state provate.

## Impostazioni

`NYRaceRevived.ini`, accanto al gioco (aprilo con il Blocco note):

| Sezione | Chiave | Valori (predefinito per primo) | Effetto |
| --- | --- | --- | --- |
| `[game]` | `language` | `English`, `French`, `German`, `Italian`, `Spanish`, `Portuguese` | la scrive il programma d'avvio |
| `[game]` | `quality` | `2`, `1`, `0` | dettaglio: alto, medio, basso |
| `[display]` | `mode` | `borderless`, `window`, `exclusive` | schermo intero, finestra, o modalità a schermo intero del monitor |
| `[display]` | `width`, `height` | `0`, una misura | solo finestra ed exclusive; 0 = automatica |
| `[display]` | `antialiasing` | `4`, `0`, `2`, `8` | bordi più morbidi |
| `[display]` | `anisotropy` | `16` ... `1` | superfici più nitide in lontananza (1 = spento) |
| `[display]` | `vsync` | `1`, `0` | aspetta lo schermo |
| `[display]` | `max_fps` | `0`, un numero | limite di immagini al secondo (0 = nessuno) |
| `[controller]` | | | i pulsanti, elencati nel file |
| `[launcher]` | `ask` | `1`, `0` | 0 avvia subito il gioco (tieni premuto Maiusc per scegliere di nuovo) |
| `[port]` | `log` | `1`, `0`, `2` | `NYRaceRevived.log`: normale, spento, dettagliato |

## Compilare

Servono Python 3 (con `capstone` solo per gli strumenti di analisi), 7-Zip e Visual Studio 2022 con C++. Il gioco non è
in questo repository: `tools\build.py` legge un'immagine del CD originale (un disco, sei lingue; quella usata qui è di
674.891.776 byte, SHA-256 `0173f24da234a5a9a07fd1bf7dd00cb61884e0ef0f7e92217bbad7e9eba5cd02`).

```
pwsh -File tools/make_dist.ps1 -Iso "percorso\del\disco.iso"
```

Scrive `dist\NewYorkRace\` e `dist\New-York-Race-Revived.zip`. Per lo sviluppo, `python tools\build.py` (con l'immagine
in `iso\NY_RACE.iso`) crea `game\` e `build.bat` ci mette la DLL e il programma d'avvio.

Il contenuto delle cartelle e i test automatici sono descritti nel [README inglese](README.md); come funzionano il
gioco e il port è in `NOTES.md` (in inglese).

## Licenza

Il codice di questo repository è sotto [licenza MIT](LICENSE). New York Race e i suoi dati appartengono ai rispettivi
titolari dei diritti.

## Supporto

Questo progetto è gratuito. Se ti è utile, puoi [offrirmi un caffè su Ko-fi](https://ko-fi.com/xsauroxplayer).
