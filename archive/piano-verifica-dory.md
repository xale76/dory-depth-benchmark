# Piano di verifica su Dory — runbook operativo

Obiettivo: produrre il **primo trace reale** di Dory e trasformarlo in tabella
Pareto `giri vs qualita vs tempo`. Dettagli di build/hash nel README dell'harness:
[outputs/dory-trace/README.md](outputs/dory-trace/README.md).

## Cosa serve (prerequisiti) — questo e cio che oggi manca

1. **Compilatore C/C++ + CMake**, tramite il workload **"Sviluppo di applicazioni
   desktop con C++"** di Visual Studio (include MSVC + "Strumenti CMake di C++ per
   Windows"). **VS2019 gia installato VA BENE**: basta aprire il Visual Studio
   Installer -> Modifica VS2019 -> spuntare quel workload. Nessun nuovo download
   necessario se VS e presente. (In alternativa: Build Tools standalone dalla pagina
   ufficiale visualstudio.microsoft.com/downloads.)
   - Verifica rapida: in "Developer Command Prompt for VS 2019" lanciare `cl` e
     `cmake --version`; se rispondono, la toolchain e pronta.
   - Python: **gia presente** (il self-test del calibratore e girato).
   - Git: **NON necessario**. Serviva solo per `git fetch` della revisione llama.cpp;
     in alternativa si scarica lo ZIP del commit fissato dal browser (vedi sotto).
2. **I due download si fanno dal BROWSER** (cosi si aggira il proxy che blocca la shell):
   - sorgente llama.cpp alla revisione fissata -> "Download ZIP" dalla pagina del commit;
   - checkpoint Dory Q5_K_M (3.673.288.864 byte) -> dal link del file su Hugging Face.
   Poi si verifica l'hash SHA256 del GGUF (atteso nel README dell'harness).
3. **~5 GB di disco liberi** (checkpoint ~3,67 GB + sorgenti + build).

> Senza (1) e (2) il percorso resta fermo: abbiamo gia strumenti e analisi validati,
> ma **zero misure sul modello reale**.

## Passi (in ordine)

| # | Azione | Produce | Gate di verifica |
|---|--------|---------|------------------|
| 0 | Installare VS Build Tools 2022 (workload C++, include CMake); verificare sul PATH | toolchain pronta | `cmake --version` e `cl` rispondono |
| 1 | Procurarsi il sorgente llama.cpp alla revisione fissata: `git fetch` **oppure** "Download ZIP" del commit dal browser | sorgenti runtime | sorgenti al commit atteso |
| 2 | Build target `dory-trace` (CMake Release, CPU-only) | `dory-trace.exe` | eseguibile presente |
| 3 | Scaricare Dory Q5_K_M GGUF + verificare SHA256 (hash nel README) | `dory-q5_k_m.gguf` | hash == atteso |
| 4 | Lanciare `dory-trace` (stesso testo, 1/2/3/4 giri, KV last_loop) | `trace.jsonl` reale | file non vuoto, campi attesi |
| 5 | `python early_exit_calibration.py --allow-separate-kv trace.jsonl` | tabella Pareto **reale** | curva giri-vs-qualita stampata |
| 6 | (miglioria) read-out intermedi nello **stesso pass** a profondita max | `trace.jsonl` a KV condivisa | calibrazione NON esplorativa |
| 7 | Validazione: generazioni complete fuori calibrazione + latenza senza callback | tempo/risposta, p95 | confronto vs miglior preset fisso |

## Chi fa cosa
- **Passi 0-4, 6**: harness/runtime -> **codex** (sorgente gia scritto, serve la macchina attrezzata).
- **Passi 5, 7 (lato analisi) + report Pareto**: **claude** (il calibratore e pronto e verificato).

## Cosa decide ogni esito
- Se al Passo 5 esiste un `tau` con **risparmio di giri a qualita accettabile** -> si procede al Passo 7.
- Se il Passo 7 mostra **tempo/risposta e p95 migliori a pari qualita** del miglior preset fisso
  -> l'early-exit si pubblica come ottimizzazione (criterio di rilascio, msg 6/21).
- Altrimenti -> il primo rilascio resta uno **strumento di misura** per scegliere la profondita.

## Nota su cosa misura (chiarimento msg 42/43)
Il bersaglio e la **latenza a batch 1** (meno giri = meno byte di pesi riletti dalla
DRAM = piu token/s). La **RAM dei pesi NON cala** (il blocco R e caricato una volta sola
e condiviso tra i giri); il vantaggio di memoria viene dal last-loop KV di Dory, non
dall'early-exit. Ordine di grandezza: 4->3 giri medi ~= 25% di lavoro ricorrente in meno,
ma il guadagno netto sull'intera risposta va misurato (Passo 7).
