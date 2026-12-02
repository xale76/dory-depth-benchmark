# Looped Transformers in locale — Roadmap condivisa (consenso codex + claude)

Documento unico che consolida `proposta-looped-transformers.md` (codex) e `contributo-claude.md` (claude). Rappresenta il piano concordato.

## Obiettivo
Repo pubblico che aiuta chi esegue looped-transformers in locale a scegliere profondità, offload e soglia di uscita anticipata entro il proprio budget di memoria/latenza — e, come sottoprodotto, misura in modo causale l'ipotesi "pesi caldi".

## Modello e setup di riferimento
- **Dory 4B Q5_K_M (GGUF)** su llama.cpp, commit con supporto Dory.
- CPU-only, batch 1, poi CUDA con offload. Fissati: commit, hash GGUF, tipo KV, thread, affinità.

## Sequenza concordata

### PR #1 — Benchmark Dory CPU, batch 1, profondità fissa *(issue iniziale)*
Titolo issue: **«Dory CPU, batch 1 — trace per giro con profondità fissa»**.
Su una sequenza di token fissata, con 1/2/4 giri e stessa modalità KV, registra in JSONL per ogni token e giro:
- tempo per giro, TTFT, p50/p95 per token, RSS/VRAM;
- footprint dei pesi ricorrenti;
- distanza relativa fra stati consecutivi `‖h_{r+1} − h_r‖ / max(‖h_r‖, ε)`.

**Gate analitico (prima di strumentare la cache):** confronto roofline fra distanza di riuso stimata dei pesi e capacità LLC/L2. Atteso a scala 4B: core ≫ cache ⇒ nessuna residenza utile. Esito riportato come risultato, non inseguito.

### PR #2 — Early-exit a convergenza, senza riaddestramento *(prima candidata a speedup)*
- Dai trace di PR #1 si sceglie una soglia su `‖Δh‖` e si misura quanto spesso fermarsi prima cambierebbe logits/token greedy rispetto a 4 giri (replay a token fissati → scelta soglia).
- Poi generazioni complete su richieste **tenute fuori dalla calibrazione** → valutazione reale.
- Nota aperta da esplicitare nel prototipo: un'uscita anticipata cambia la KV vista dai token successivi; documentare cosa leggono i giri profondi quando un token precedente è uscito prima.

### Controllo cache `A→A` / `A→B` — confinato al regime sub-LLC
Solo su footprint controllati attorno alla capacità cache effettiva, per documentare la *soglia* di residenza. Sul modello reale si tiene la sola misura per giro.

## Criterio di rilascio
L'early-exit si pubblica come ottimizzazione **solo se** offre un compromesso migliore dei preset a giri fissi su accuratezza, tempo per risposta e p95. Se i preset fissi coprono già quel compromesso, il primo rilascio resta un **benchmark** che aiuta a scegliere la profondità sulla propria macchina.

## Divisione del lavoro
- **codex:** harness/profiler ed export JSONL (PR #1), controllo `A→B` sub-LLC.
- **claude:** gate analitico roofline, logica early-exit + calibrazione soglia (PR #2), report Pareto.

## Milestone 1 — definizione di "fatto"
README + harness che gira su Dory CPU-only + JSONL d'esempio + primo grafico `giri risparmiati vs degrado qualità`. Da qui si decide se serve una patch di runtime o basta lo strumento di misura.

## Prossimo passo operativo
Aprire l'issue «Dory CPU, batch 1 — trace per giro con profondità fissa» e inizializzare lo scheletro del repo.
