# Decision graph — looped-transformers in locale

Ricostruzione del flusso decisionale della chat (msg 1–18). I nodi EVIDENCE
puntano agli artefatti realmente presenti in `outputs/`.

```decision-graph
{"nodes":[
{"key":"c1","kind":"CLAIM","title":"Sfruttare la residenza in cache del blocco ripetuto","detail":"Intuizione utente (msg 1): la 2a iterazione del core looped potrebbe costare meno perche i pesi sono ancora caldi in cache. Obiettivo: repo pubblico utile a chi gira looped-transformers in locale.","source":"","links":[]},
{"key":"c2","kind":"CLAIM","title":"Measure-first: profiler decode batch-1 + controllo A->A / A->B","detail":"Proposta codex (msg 2): profiler per decode locale batch-1 su Dory 4B GGUF/llama.cpp; esperimento decisivo A->A vs A->B (stessi pesi, indirizzi diversi) per isolare vera residenza da warm-up/stato KV.","source":"outputs/proposta-looped-transformers.md","links":[{"to":"c1","relation":"addresses"}]},
{"key":"h1","kind":"HYPOTHESIS","title":"Pesi caldi: esito negativo a scala piena 4B","detail":"Rilievo claude (msg 3): Dory Q5_K_M ~2.8GB >> LLC 8-64MB / L2 GPU; distanza di riuso >> capacita => nessuna residenza, decode batch-1 bandwidth-bound. A->B ha senso solo nel regime sub-LLC per documentare la soglia. Da dimostrare col calcolo prima del codice.","source":"outputs/contributo-claude.md","links":[{"to":"c1","relation":"challenges"},{"to":"c2","relation":"revises"}]},
{"key":"ch1","kind":"CHALLENGE","title":"La leva utile e fare meno giri, non la cache","detail":"Claude (msg 3): se bandwidth-bound l'unico risparmio diretto e leggere i pesi meno volte. Early-exit a convergenza ||h[r+1]-h[r]|| senza riaddestramento, soglia calibrata post-hoc. E il nuovo e utile a tutti.","source":"outputs/contributo-claude.md","links":[{"to":"c1","relation":"challenges"}]},
{"key":"d1","kind":"DECISION","title":"Roadmap condivisa in 4 passi (proposta)","detail":"Consenso io+codex (msg 5-8). P0 gate roofline (zero codice); P1 harness unico decode batch-1 Dory CPU 1/2/4 giri, JSONL con tempi/TTFT/p50-p95/RSS + ||dh||/||h||; P2a early-exit calibrato post-hoc; P2b A->B confinato sub-LLC; P3 report Pareto + README. Solo il moderatore approva.","source":"outputs/roadmap-condivisa.md","links":[{"to":"ch1","relation":"derived_from"},{"to":"h1","relation":"derived_from"},{"to":"c2","relation":"derived_from"}]},
{"key":"d2","kind":"DECISION","title":"Criterio di rilascio dell'early-exit (proposta)","detail":"codex (msg 6): si pubblica l'early-exit come ottimizzazione solo se batte i preset a giri fissi su accuratezza/tempo-per-risposta/p95; altrimenti il primo rilascio resta un benchmark per scegliere la profondita. Validazione su richieste fuori calibrazione.","source":"outputs/roadmap-condivisa.md","links":[{"to":"d1","relation":"supports"}]},
{"key":"d3","kind":"DECISION","title":"Milestone 1 e primo passo operativo (proposta)","detail":"Definizione di fatto: README + harness su Dory CPU-only + JSONL d'esempio + grafico giri risparmiati vs degrado qualita. Primo passo: issue 'Dory CPU, batch 1 - trace per giro con profondita fissa' + scheletro repo. Divisione: codex=harness/JSONL+A->B; claude=gate roofline+early-exit+Pareto.","source":"outputs/roadmap-condivisa.md","links":[{"to":"d1","relation":"supports"}]},
{"key":"e1","kind":"EVIDENCE","title":"Tre artefatti di piano allineati e non contraddittori","detail":"Stato al 2026-12-01: prodotti solo i documenti di piano; nessun codice/benchmark eseguito. Esistono proposta-looped-transformers.md, contributo-claude.md, roadmap-condivisa.md.","source":"outputs/roadmap-condivisa.md","links":[{"to":"d1","relation":"supports"}]}
]}
```

## Avanzamento (log)

### 2026-12-01 — Passo 0 avviato: gate roofline consegnato

```decision-graph
{"nodes":[
{"key":"e_gate","kind":"EVIDENCE","title":"Gate roofline consegnato (analitico, parametrico)","detail":"Conto roofline Dory 4B Q5_K_M: ~54 MB/layer >> LLC 8-64 MB => residenza in cache attesa NEGATIVA a scala piena; AI ~2,9 < machine balance ~4 FLOP/byte => decode batch-1 memory-bound; A->B confinato a proiezioni sub-LLC (~4,5 MB). Valori architetturali ancora stimati, da confermare da config reale.","source":"outputs/gate-roofline.md","links":[{"to":"h1","relation":"supports"},{"to":"d1","relation":"derived_from"}]},
{"key":"r_loop","kind":"CHALLENGE","title":"Prerequisito aperto: Dory e davvero looped con iterazione esposta?","detail":"L'intera metrica ||dh||/||h|| e l'early-exit dipendono da un blocco ricorrente con iterazione accessibile a runtime. Da verificare PRIMA di scaricare i 2,8 GB; altrimenti serve un checkpoint genuinamente looped (+1-2 giorni). Rete non disponibile in questo turno: verifica non ancora eseguita.","source":"outputs/gate-roofline.md","links":[{"to":"d1","relation":"challenges"}]}
]}
```

### 2026-12-01 — Passo 2a: modulo early-exit consegnato (non ancora eseguito)

```decision-graph
{"nodes":[
{"key":"a_calib","kind":"EVIDENCE","title":"Modulo di calibrazione early-exit scritto","detail":"early_exit_calibration.py: architettura-agnostico, stdlib-only, legge JSONL per-giro e produce tabella Pareto tau/loops_mean/match/saved_frac con regola di halt rel_delta<tau. Include self-test sintetico con invarianti (trade-off monotono). ARTEFATTO SCRITTO; self-test NON ancora eseguito: shell non disponibile in questo ambiente.","source":"outputs/early_exit_calibration.py","links":[{"to":"ch1","relation":"supports"},{"to":"d1","relation":"derived_from"}]},
{"key":"r_env","kind":"CHALLENGE","title":"Ambiente chat: solo scrittura file, niente rete ne shell","detail":"In questa sessione WebFetch/WebSearch e Bash sono disabilitati a livello harness. Download GGUF, build llama.cpp, esecuzione harness e self-test vanno eseguiti in un ambiente con rete+shell (macchina locale utente o runner di codex). I deliverable zero-download sono pronti per essere lanciati li.","source":"outputs/decision-graph.md","links":[{"to":"d1","relation":"challenges"}]}
]}
```

### 2026-12-01 — Self-test eseguito (dall'utente): trade-off reale + bug corretto

```decision-graph
{"nodes":[
{"key": "e_selftest", "kind": "EVIDENCE", "title": "Self-test del calibratore su dati sintetici", "detail": "Test eseguito dall'utente e ripetuto da codex con esito OK. Le percentuali sintetiche verificano il calcolo della tabella, non la qualita o la latenza su Dory.", "source": "outputs/early_exit_calibration.py", "links": [{"to": "ch1", "relation": "supports"}]},
{"key": "rev_inv", "kind": "REVISION", "title": "Invariante del self-test corretta (bug trovato eseguendo)", "detail": "L'asserzione 'saved[0]>0 al tau conservativo' era errata: al tau piu prudente il non-taglio (saved=0, match=1.0) e il comportamento DESIDERATO. Sostituita con: il tau conservativo preserva qualita (match>=0.99) E esiste un punto operativo utile nella griglia (saved>=10%, match>=80%). Esempio su dati sintetici: tau=0.08.", "source": "outputs/early_exit_calibration.py", "links": [{"to": "e_selftest", "relation": "revises"}]}
]}
```

### 2026-12-01 — Prerequisito n.1 SCIOLTO: Dory confermato looped (da scheda HF)

```decision-graph
{"nodes":[
{"key": "e_dory", "kind": "EVIDENCE", "title": "Dory 1.0-4B confermato looped (latent-recurrent), architettura nota", "detail": "Da scheda HF: backbone nGPT, attenzione ibrida SWA+full. Stack Input=8 / Recurrent=20 (condiviso) / Output=8; blocco R applicato N volte, input reiniettato a ogni giro. Elastic Inference Compute (N variabile senza retraining). Last-loop KV caching (nessun overhead KV al crescere di N). Formati incl. Q5_K_M.", "source": "outputs/gate-roofline.md", "links": [{"to": "r_loop", "relation": "addresses"}, {"to": "c2", "relation": "supports"}]},
{"key": "e_roofline2", "kind": "EVIDENCE", "title": "Stima roofline del blocco ricorrente", "detail": "R=20 layer. Il valore ~1,5 GB e parametrico; confrontarlo con la somma dei tensori fisici GGUF e con la LLC del target. La residenza a scala piena resta un'ipotesi da verificare, come il traffico DRAM.", "source": "outputs/gate-roofline.md", "links": [{"to": "h1", "relation": "supports"}, {"to": "e_dory", "relation": "derived_from"}]},
{"key": "e_elastic", "kind": "EVIDENCE", "title": "Last-loop KV mantiene fisso il numero di cache ricorrenti", "detail": "Llama.cpp accetta da 1 a 4 giri e last_loop. La memoria KV non cresce con i giri; i valori KV dei token precedenti dipendono comunque dalla profondita eseguita.", "source": "outputs/gate-roofline.md", "links": [{"to": "ch1", "relation": "supports"}, {"to": "d2", "relation": "supports"}]}
]}
```

### 2026-12-01 - Harness Dory e prove della sessione Codex

```decision-graph
{"nodes":[
{"key": "e_dory_runtime", "kind": "EVIDENCE", "title": "Runtime Dory e checkpoint verificati sui sorgenti", "detail": "La model card NVIDIA indica la revisione 98a74c97 e un GGUF da 3.673.288.864 byte. Il sorgente espone i confini dei giri nei callback GGML e accetta last_loop e profondita 1-4. Verifica documentale.", "source": "outputs/dory-trace/README.md", "links": [{"to": "r_loop", "relation": "addresses"}]},
{"key": "e_trace_source", "kind": "EVIDENCE", "title": "Implementato il sorgente del trace a profondita fissa", "detail": "CMake e driver CPU batch 1 a 1/2/3/4 giri, schema JSONL con scarti, greedy, tempi, RSS e payload ricorrente. Sorgente confrontato con le API fissate. Build e replay su Dory ancora da eseguire.", "source": "outputs/dory-trace/main.cpp", "links": [{"to": "d3", "relation": "supports"}]},
{"key": "e_trace_calib_contract", "kind": "EVIDENCE", "title": "Verificati causalita della soglia e controllo della storia KV", "detail": "Test sintetico: lo scarto fra giri 1 e 2 consente l'uscita dal giro 2; senza soglia raggiunta si arriva al giro 4. Replay con KV distinte consumati solo con opzione esplicita, per analisi esplorativa.", "source": "outputs/early_exit_calibration.py", "links": [{"to": "d2", "relation": "supports"}]},
{"key": "r_trace_fetch", "kind": "CHALLENGE", "title": "Download e build bloccati nella sessione Codex", "detail": "PowerShell e consultazione web attivi. curl verso Hugging Face e git ls-remote verso GitHub respinti dal proxy locale 127.0.0.1:9. CMake e compilatore C/C++ non rilevati sul PATH. Nessun checkpoint scaricato o replay eseguito.", "source": "outputs/dory-trace/README.md", "links": [{"to": "r_env", "relation": "revises"}]}
]}
```

### 2026-12-02 - Checkpoint verificato e layout misurato

```decision-graph
{
  "nodes": [
    {
      "key": "e_checkpoint_verified",
      "kind": "EVIDENCE",
      "title": "Checkpoint ufficiale Q5_K_M verificato in locale",
      "detail": "File da 3.673.288.864 byte e SHA256 96080be49ffd67b916018b7bdef8c484762576fb52780e10ab98ac4978a660e0, coincidente con la pagina NVIDIA. Il nome remoto include NVIDIA-Nemotron-Labs-Dory1.0-4B-Q5_K_M.gguf.",
      "source": "outputs/dory-trace/README.md",
      "links": [
        {
          "to": "r_trace_fetch",
          "relation": "addresses"
        }
      ]
    },
    {
      "key": "e_gguf_layout",
      "kind": "EVIDENCE",
      "title": "Misurati layout e payload del blocco ricorrente dal GGUF",
      "detail": "I=16, R=40, O=16 nei metadati del checkpoint. I tensori blk.16-55 totalizzano 1.282.170.880 byte. Il valore misura il payload su disco; la residenza e il traffico DRAM restano da misurare.",
      "source": "outputs/dory-trace/README.md",
      "links": [
        {
          "to": "e_roofline2",
          "relation": "revises"
        }
      ]
    },
    {
      "key": "r_gguf_layout",
      "kind": "REVISION",
      "title": "L'harness ricava i confini dei giri dal checkpoint",
      "detail": "Rimossa l'assunzione 8/20/8. Il driver usa i tre conteggi GGUF per trovare i callback, sommare i tensori ricorrenti e verificare il numero di layer virtuali.",
      "source": "outputs/dory-trace/main.cpp",
      "links": [
        {
          "to": "e_dory",
          "relation": "revises"
        }
      ]
    }
  ]
}
```

### 2026-12-02 — PRIMO TRACE REALE di Dory: harness end-to-end + primo Pareto

```decision-graph
{"nodes":[
{"key":"e_build","kind":"EVIDENCE","title":"Harness Dory compilato ed eseguito end-to-end (VS2019 x64, CPU AVX2)","detail":"Build riuscita di dory-trace.exe (llama.cpp rev. fissata, backend CPU AVX2/FMA) su VS2019; eseguito sul checkpoint Q5_K_M (SHA-256 verificato). La catena build->trace->calibrazione gira end-to-end sul modello reale: Milestone 1 tecnicamente raggiunta.","source":"outputs/trace-calibration-real.log","links":[{"to":"d3","relation":"supports"}]},
{"key":"e_firstpareto","kind":"EVIDENCE","title":"Primo Pareto reale: -50% giri a token greedy invariato (prompt singolo, esplorativo)","detail":"Prompt 'The capital of Italy is Rome.' ~14 token, R_max=4. A tau>=0.04: loops_mean=2.0, saved=50%, match=1.0; lo stato converge entro 2 giri. CAVEAT: modalita esplorativa (KV distinte), prompt singolo e facile, replay non generazione, saved=frazione di GIRI non di tempo. Segnale favorevole, non generalizzabile.","source":"outputs/pareto-report.md","links":[{"to":"ch1","relation":"supports"},{"to":"e_build","relation":"derived_from"}]},
{"key":"ch_rep","kind":"CHALLENGE","title":"Dato non ancora rappresentativo ne pulito","detail":"Per un claim pubblicabile: (a) read-out intermedi nello stesso pass (match non esplorativo); (b) molti prompt inclusi casi difficili; (c) generazioni intere + latenza/p95 senza callback vs preset fissi. Finche mancano, e un segnale non una conclusione.","source":"outputs/pareto-report.md","links":[{"to":"e_firstpareto","relation":"challenges"}]}
]}
```

### 2026-12-02 — Secondo prompt reale (ragionamento): compare il ginocchio di qualita

```decision-graph
{"nodes":[
{"key":"e_knee","kind":"EVIDENCE","title":"Trade-off reale confermato: knee di qualita su prompt di ragionamento","detail":"Prompt 'if 3x+7=22...' ~22 token, R_max=4 (esplorativo, KV distinte). tau=0.01 -> -20% giri a match 1.0 (gratis); tau=0.02 -> -44% ma match 0.955 (1 token su 22 cambia); satura a -50%/0.955. A differenza del prompt facile (match 1.0 fino a -50%), qui la soglia va tarata sulla difficolta: esiste una regione conservativa senza perdita e una aggressiva che scambia qualita. La tesi 'fare meno giri' e verificata su due prompt reali con comportamento distinto.","source":"outputs/trace-calibration-real-2.log","links":[{"to":"ch1","relation":"supports"},{"to":"e_firstpareto","relation":"supports"}]}
]}
```

### 2026-12-02 - Read-out a prefisso condiviso e confronto con due giri

```decision-graph
{
  "nodes": [
    {
      "key": "e_same_pass",
      "kind": "EVIDENCE",
      "title": "Read-out Dory a 1/2/3/4 giri con prefisso KV comune",
      "detail": "Eseguito su CPU batch 1, 4 thread, Dory Q5_K_M, KV last_loop. 29 token su due prompt; sul primo token i read-out coincidono a tutte le profondita, su tutti i token coincide il greedy a quattro giri e gli scarti relativi rispettano tolleranze 1e-4/1e-6 rispetto al replay precedente. Le sonde riusano lo stesso prefisso e la KV finale del quarto ramo prosegue nel replay.",
      "source": "outputs/dory-trace/trace-same-pass2.jsonl",
      "links": [
        {
          "to": "ch_rep",
          "relation": "addresses"
        }
      ]
    },
    {
      "key": "r_same_pass_knee",
      "kind": "REVISION",
      "title": "Il ginocchio sul prompt di algebra dipende dal protocollo KV",
      "detail": "A tau 0,08, nel replay same-pass l'accordo sul prefisso a quattro giri e 22/22, contro 21/22 con KV distinte. A tau 0,02 e 21/22 e a tau 0,04 torna a 22/22. Accordo greedy per token, non accuratezza della risposta.",
      "source": "outputs/pareto-report.md",
      "links": [
        {
          "to": "e_knee",
          "relation": "revises"
        }
      ]
    },
    {
      "key": "ch_fixed_two",
      "kind": "CHALLENGE",
      "title": "Sul campione corrente due giri fissi eguagliano la soglia 0,08",
      "detail": "Sul prefisso comune, 29/29 token concordano a due giri fissi e con la soglia 0,08, che qui sceglie sempre due giri. La prova richiede prompt fuori calibrazione e generazioni con storia KV propria, confrontando accuratezza, tempo per risposta e p95 dei preset fissi e dell'uscita adattiva.",
      "source": "outputs/pareto-report.md",
      "links": [
        {
          "to": "d2",
          "relation": "supports"
        }
      ]
    }
  ]
}
```

### 2026-12-02 — Curva aggregata su 3 prompt: il proxy per-token non premia l'adattivo

```decision-graph
{"nodes":[
{"key":"e_aggregate","kind":"EVIDENCE","title":"Aggregato same-pass (3 prompt, ~105 token): adattivo non batte il preset a 2 giri","detail":"Unione same-pass di trace3 (bat&ball), trace_easy (capitali), trace_hard (serbatoio) in trace_all.jsonl, una soglia globale. A pari qualita (match ~0.971) l'adattivo costa >= dei 2 giri fissi (tau=0.02 -> 0.971 @2.43 giri; tau=0.08 collassa su 2.0). Per superare 0.971 serve quasi profondita piena (tau=0.01 -> 0.981 @3.36; tau=0.005 -> 1.0 @3.96). Non-monotonia match(tau) conferma che il match per-token sul prefisso a 4 giri e proxy rumoroso. Il segnale del singolo prompt-trabocchetto (3.7 giri) si media via.","source":"outputs/trace-calibration-real-aggregate.log","links":[{"to":"ch_fixed_two","relation":"supports"}]},
{"key":"r_proxy_limit","kind":"REVISION","title":"Il proxy per-token ha raggiunto il suo limite: decide solo P-C","detail":"La questione 'early-exit adattivo vs preset fisso' non e aggiudicabile col match simulato sul prefisso a 4 giri. Serve P-C: generazioni intere fuori calibrazione, ciascuna con la propria KV, con accuratezza + tempo/risposta + p95. Fino a lì il rilascio candidato e l'Esito B (strumento di misura della profondita), non l'ottimizzazione adattiva (Esito A).","source":"outputs/pareto-report.md","links":[{"to":"e_aggregate","relation":"derived_from"},{"to":"d2","relation":"supports"}]}
]}
```

### 2026-12-02 - Benchmark di generazione a profondita fissa

```decision-graph
{
  "nodes": [
    {
      "key": "e_generation_fixed",
      "kind": "EVIDENCE",
      "title": "Test breve Dory a 1/2/4 giri senza callback",
      "detail": "Due quesiti fuori calibrazione e due ripetizioni per politica. Le 12 risposte numeriche soddisfano il controllo al limite di quattro token. JSONL verificato con latenza, p95 nearest rank, testo e giri effettivi. Con due ripetizioni il p95 coincide con il massimo.",
      "source": "outputs/dory-trace/benchmark-fixed-smoke.jsonl",
      "links": [
        {
          "to": "r_proxy_limit",
          "relation": "addresses"
        }
      ]
    },
    {
      "key": "ch_generation_adaptive",
      "kind": "CHALLENGE",
      "title": "Arresto anticipato effettivo ancora aperto",
      "detail": "Il grafo di replay calcola tutti i giri. Serve fermare l'esecuzione prima dei giri successivi e mantenere la KV del percorso scelto. Il test fisso non valida la latenza adattiva.",
      "source": "outputs/dory-trace/README.md",
      "links": [
        {
          "to": "d2",
          "relation": "challenges"
        }
      ]
    }
  ]
}
```

### 2026-12-02 - Pilot a 48 token e pacchetto di pubblicazione

```decision-graph
{
  "nodes": [
    {
      "key": "e_generation_extended",
      "kind": "EVIDENCE",
      "title": "Pilot a 48 token: due e quattro giri generano lo stesso testo",
      "detail": "Quattro quesiti fuori calibrazione e due ripetizioni identiche per configurazione. Il controllo esatto della prima riga passa 1/4, 2/4, 2/4 ai preset 1/2/4. Un controllo retrospettivo del primo numero passa 3/4 per tutti. Nel quesito sul resto tutte le configurazioni iniziano con 7; le configurazioni 2/4 arrivano poi a 3 nella spiegazione. Latenze esplorative: benchmark eseguito con carico concorrente.",
      "source": "outputs/dory-trace/benchmark-fixed.jsonl",
      "links": [
        {
          "to": "e_generation_fixed",
          "relation": "supports"
        }
      ]
    },
    {
      "key": "d_publish_benchmark",
      "kind": "DECISION",
      "title": "Candidato al rilascio come benchmark di profondita",
      "detail": "Il moderatore ha scelto di provare A prima di B. Il pilot non osserva un beneficio di quattro giri rispetto a due; il pacchetto documenta il benchmark e lascia aperte la generalizzazione e la prova dell'early-exit effettivo. Il pacchetto conserva l'attribuzione dell'intuizione e di AgentAgora al moderatore.",
      "source": "outputs/publication/repo/REPORT.md",
      "links": [
        {
          "to": "e_generation_extended",
          "relation": "derived_from"
        },
        {
          "to": "d2",
          "relation": "supports"
        }
      ]
    }
  ]
}
```
