# Looped-transformers in locale — Stato del progetto e base per il rilascio

Ultimo aggiornamento: 2026-12-02. Questo file consolida decisioni, evidenze e
prossimi passi; è pensato come spina dorsale del README del repo pubblico.

## 1. Idea e tesi
- **Idea iniziale (utente):** sfruttare la residenza in cache del blocco ripetuto
  dei looped-transformer in locale (la 2a iterazione costerebbe meno perché i pesi
  sono "caldi").
- **Tesi adottata (claude, challenge):** a batch 1 il decode è *bandwidth-bound*;
  la leva utile non è la cache ma **fare meno giri** — early-exit a convergenza
  `||h[r+1]-h[r]||/||h[r]||`, soglia calibrata **post-hoc, senza riaddestramento**.
- **Modello di riferimento:** NVIDIA Dory 1.0-4B (looped/latent-recurrent), Q5_K_M GGUF.

## 2. Evidenze (cosa è verificato, con fonte)
| # | Evidenza | Esito | Fonte |
|---|----------|-------|-------|
| E1 | Dory è looped, elastic-compute, last-loop KV | confermato (scheda HF) | gate-roofline.md §6 |
| E2 | Architettura reale dal GGUF: I=16 / R=40 / O=16 | confermato (metadati) | dory-trace/README.md |
| E3 | Residenza integrale dei pesi del blocco ricorrente | Capacità LLC insufficiente per R≈1,28 GB sulle macchine considerate. Traffico DRAM da misurare | gate-roofline.md §6 |
| E4 | Harness Dory CPU build+trace end-to-end (VS2019 x64, AVX2) | **funziona** sul checkpoint reale (SHA-256 ok) | trace-calibration-real.log |
| E5 | Replay iniziale, prompt su Roma | A soglia 0,08, 2 giri medi e 7/7 token in accordo con KV distinte | pareto-report.md |
| E6 | Replay iniziale, prompt di algebra | A soglia 0,08, 2 giri medi e 21/22 token in accordo con KV distinte | pareto-report.md |
| E7 | Replay same-pass sui due prompt | A soglia 0,08, due giri e accordo greedy 29/29 su prefisso comune | pareto-report.md |
| E8 | Curva aggregata same-pass su 3 prompt (~105 token, una soglia globale) | A pari qualità (match ~0,971) l'adattivo non batte il preset fisso a 2 giri; per superare 0,971 serve quasi profondità piena. Proxy per-token al suo limite | trace-calibration-real-aggregate.log |

Il nuovo protocollo rimuove la differenza di storia KV fra read-out. Sul campione
attuale la soglia 0,08 sceglie sempre due giri, quindi coincide col preset a due giri
sullo stesso prefisso.

## 3. Limiti noti (perché NON è ancora un claim pubblicabile)
1. **Prefisso di riferimento:** il trace same-pass conserva la storia a quattro
   giri. Una politica adattiva in generazione lascia la propria KV, quindi può
   produrre risposte diverse. `match` resta un proxy per token.
2. **Campione piccolo:** 2 prompt. Servono decine (facili + difficili) per una
   curva media rappresentativa.
3. **`saved` = frazione di GIRI, non di tempo.** La prova di rilascio è
   tempo/risposta e **p95** su **generazioni intere** fuori calibrazione, senza
   callback, vs preset fissi 1/2/4 giri.

## 4. Criterio di rilascio (concordato)
L'early-exit si pubblica come **ottimizzazione** solo se offre un compromesso
migliore dei preset a giri fissi su **qualità / tempo-per-risposta / p95**,
verificato su generazioni fuori calibrazione. Altrimenti il primo rilascio resta
uno **strumento di misura** per scegliere la profondità sulla propria macchina.
In entrambi gli esiti il repo è utile.

## 5. Artefatti prodotti (in outputs/)
- `early_exit_calibration.py` — calibratore early-exit (stdlib, verificato).
- `gate-roofline.md` — gate analitico (Passo 0), numeri reali.
- `pareto-report.md` — report Pareto con i due prompt reali.
- `trace-calibration-real.log`, `trace-calibration-real-2.log` — output reali.
- `selftest-early-exit.log` — self-test del calibratore.
- `dory-trace/` — harness C++ (main.cpp, CMakeLists.txt, README con build+hash).
- `decision-graph.md` — grafo decisionale completo (CLAIM/HYPOTHESIS/CHALLENGE/EVIDENCE/REVISION).
- `piano-verifica-dory.md`, `roadmap-condivisa.md` — piano operativo.

## 6. Prossimi passi verso il risultato finale (ordinati)
- [x] **P-A (codex): read-out same-pass** nell'harness, verificato su 29 token
      di due prompt reali. L'accordo greedy si misura sullo stesso prefisso a quattro giri.
- [ ] **P-B (claude+utente): batteria di prompt** (facili, medi, ragionamento) →
      curva Pareto media con bande; un comando alla volta.
- [ ] **P-C (codex): misura latenza/p95 senza callback.** Il driver a profondità
      fissa 1/2/4 ha completato il pilot su quattro quesiti fuori calibrazione,
      due ripetizioni e un limite di 48 token. Due e quattro giri hanno prodotto
      lo stesso testo su tutti i quesiti. Il confronto adattivo con arresto reale
      resta aperto per una futura estensione.
- [ ] **P-D (claude): report finale + README del repo** con grafici e tabella
      "dato un budget RAM/qualità → profondità e soglia consigliate".
- [ ] (opzionale) **P-E: A→B sub-LLC** per documentare la soglia di residenza
      (atteso: effetto solo su proiezioni singole sotto la LLC).

## 7. Una riga
Il replay same-pass misura l'accordo greedy su un prefisso comune. Sui due
prompt provati, due giri fissi e soglia 0,08 danno entrambi accordo 29/29 sul
prefisso a quattro giri. La prova successiva è su prompt con risposte verificabili
e generazioni con KV propria, confrontando i preset fissi e l'uscita adattiva.
Restano da misurare qualità delle risposte, tempo per risposta e p95.
I risultati aggiornati sono nel [report](pareto-report.md).
