# Report Pareto — prima misura reale su Dory 1.0-4B (Passo 3, v0)

Data: 2026-12-02. Fonte dati: `outputs/trace-calibration-real.log` (trace reale
prodotto da `dory-trace.exe`, calibrato con `early_exit_calibration.py`).

## Risultato (prompt singolo, esplorativo)

Prompt: "The capital of Italy is Rome." (~14 token), R_max = 4 giri, KV `last_loop`.

| tau   | giri medi | match vs 4 giri | giri risparmiati |
|-------|-----------|-----------------|------------------|
| 0.005 | 3.86      | 1.00            | 3.6%             |
| 0.01  | 2.57      | 1.00            | 35.7%            |
| 0.02  | 2.14      | 1.00            | 46.4%            |
| 0.04  | 2.00      | 1.00            | 50.0%            |
| 0.08  | 2.00      | 1.00            | 50.0%            |
| 0.16  | 2.00      | 1.00            | 50.0%            |

**Punto operativo** su questo prompt: `tau = 0.04` -> **-50% di giri ricorrenti**
con **token greedy identico** alla profondita piena (match 1.0). Lo stato nascosto
converge entro 2 giri; oltre, l'argmax non cambia.

## Secondo prompt (ragionamento): appare il ginocchio di qualita

Prompt: "Solve: if 3x+7=22, what is x? Explain step by step." (~22 token), R_max=4.

| tau   | giri medi | match vs 4 giri | giri risparmiati |
|-------|-----------|-----------------|------------------|
| 0.005 | 4.00      | 1.000           | 0%               |
| 0.01  | 3.18      | 1.000           | 20.5%            |
| 0.02  | 2.23      | 0.955           | 44.3%            |
| 0.04  | 2.05      | 0.955           | 48.9%            |
| 0.08  | 2.00      | 0.955           | 50.0%            |
| 0.16  | 2.00      | 0.955           | 50.0%            |

Qui, a differenza del prompt facile, **la qualita si rompe**: oltre tau~0.01 un token
(1 su ~22) cambia rispetto alla profondita piena. Punto operativo "gratis":
`tau=0.01` -> **-20% giri a match 1.0**. Oltre, si scambia qualita per velocita.

### Confronto (il trade-off e reale e dipende dal task)
- Prompt facile: match resta 1.0 fino a -50% giri (converge subito).
- Prompt ragionamento: -20% giri "gratis", poi ginocchio; -44% costa 1 token su 22.
- Conclusione: la soglia tau va tarata sulla difficolta; esiste una regione
  conservativa con guadagno senza perdita, e una aggressiva che scambia qualita.

## Cosa questo risultato È e cosa NON È

E' (reale):
- La prima evidenza su Dory vero (non sintetica): la metrica di convergenza
  `||dh||/||h||` esiste, e una soglia post-hoc dimezza i giri senza cambiare il
  token su questo prompt. Coerente con l'ipotesi "fare meno giri" (CHALLENGE id 4).

NON è (ancora):
1. **Qualita pulita.** Modalita esplorativa: `match` confronta greedy a profondita
   fisse con storie KV DISTINTE. La calibrazione corretta richiede i read-out
   intermedi nello STESSO pass (stesso prefisso KV). -> harness, Passo 6.
2. **Rappresentativo.** Un solo prompt corto e "facile": la risposta ("Rome") e
   immediata, quindi la convergenza rapida e attesa. Servono molti prompt, inclusi
   casi difficili (ragionamento), per vedere la distribuzione reale dei giri.
3. **Latenza misurata.** saved_frac e una frazione di GIRI, non di tempo. Il guadagno
   in tempo/risposta e p95 va misurato su generazioni intere SENZA callback
   (i callback alterano la schedulazione). -> Passo 7.

## Prossimi passi per rendere il dato pubblicabile
- [ ] Trace su un set di prompt vari (facili + difficili), non uno solo.
- [x] Read-out intermedi nello stesso pass con prefisso KV comune (Passo 6).
- [ ] Generazioni complete fuori calibrazione + latenza senza callback vs preset
      fissi 1/2/4 giri (criterio di rilascio, DECISION id 6).
- [ ] Solo se batte i preset fissi su qualita/tempo/p95 -> si pubblica come
      ottimizzazione; altrimenti il rilascio resta uno strumento di misura.

## In una riga
Il replay sullo stesso prefisso KV consente di confrontare le profondità per token. Su questi due prompt, il read-out a due giri concorda già con quello a quattro in tutte le posizioni.

## 2 dicembre — Replay con prefisso KV comune

Visual Studio 2019 x64, Dory Q5_K_M, CPU, quattro thread, batch 1, KV `last_loop`. Verificati 7 token sul prompt su Roma e 22 sul prompt di algebra. Sul primo token i quattro read-out coincidono con quelli dei replay a profondità fissa. Su tutte le posizioni, il greedy a quattro giri coincide con il replay di riferimento e gli scarti relativi passano il controllo numerico (tolleranze relativa 1e-4 e assoluta 1e-6).

| Soglia | Giri medi, Roma | Accordo, Roma | Giri medi, algebra | Accordo, algebra |
|---:|---:|---:|---:|---:|
| 0,005 | 3,8571 | 7/7 | 4,0000 | 22/22 |
| 0,01 | 2,5714 | 7/7 | 3,1818 | 22/22 |
| 0,02 | 2,1429 | 7/7 | 2,2273 | 21/22 |
| 0,04 | 2,0000 | 7/7 | 2,0455 | 22/22 |
| 0,08 | 2,0000 | 7/7 | 2,0000 | 22/22 |
| 0,16 | 2,0000 | 7/7 | 2,0000 | 22/22 |

Il risultato del prompt di algebra cambia con lo stesso prefisso. A soglia 0,08 l'accordo passa da 21/22 nel vecchio replay a 22/22. Nel nuovo replay l'accordo può anche risalire al crescere della soglia. Il read-out a tre giri diverge a una posizione in cui quello a due coincide con quello a quattro.

Il preset fisso a due giri resta il confronto decisivo. Sul prefisso di riferimento, il read-out a due giri concorda su 29/29 token, quanto la soglia 0,08, che qui sceglie sempre due giri. Nel vecchio replay con la propria KV, il preset a due giri concorda su 28/29. Questo scarto mostra perché serve una generazione completa con la storia KV della politica testata. I conteggi dei giri si riferiscono a una simulazione della soglia. Durante la raccolta dei trace sono stati eseguiti tutti e quattro i giri.

Trace verificati per [Roma](dory-trace/trace-same-pass.jsonl) e [algebra](dory-trace/trace-same-pass2.jsonl).

## 2 dicembre — Test breve di generazione a giri fissi

Due quesiti fuori calibrazione, due ripetizioni per quesito e politica, CPU a quattro thread, greedy e KV `last_loop` azzerata a ogni risposta. Tutte le ripetizioni hanno raggiunto il limite di quattro token. Il testo disponibile coincide con il valore atteso in 12 prove su 12. Il p95 per domanda coincide col massimo delle due ripetizioni.

| Quesito | Giri fissi | Giri totali per risposta | Mediana | p95 |
|---|---:|---:|---:|---:|
| 17 × 8 | 1 | 11 | 3,24 s | 3,54 s |
| 17 × 8 | 2 | 22 | 5,32 s | 6,03 s |
| 17 × 8 | 4 | 44 | 7,39 s | 7,55 s |
| Secondi in tre minuti | 1 | 10 | 3,76 s | 3,81 s |
| Secondi in tre minuti | 2 | 20 | 4,46 s | 4,85 s |
| Secondi in tre minuti | 4 | 40 | 7,34 s | 7,47 s |

Il test verifica la generazione, il conteggio dei giri effettivi e l'esportazione delle misure. Un confronto di rilascio richiede più quesiti, più ripetizioni e il runtime adattivo che salti realmente i giri. [JSONL delle misure](dory-trace/benchmark-fixed-smoke.jsonl)

## 2 dicembre — Pilot con limite di 48 token

Il riepilogo PowerShell è fallito dopo il completamento del benchmark. Le 12 righe JSONL risultano integre. Le due ripetizioni producono lo stesso testo per ogni combinazione. I preset a due e quattro giri producono a loro volta lo stesso testo su tutti e quattro i quesiti.

Il controllo strettamente numerico della prima riga passa 1/4, 2/4 e 2/4 quesiti rispettivamente. Il controllo retrospettivo del primo numero passa 3/4 per tutti e tre i preset. Sul quesito del resto tutti iniziano con 7, mentre la spiegazione a due e quattro giri calcola poi 3. La risposta rimane contraddittoria. Il carico concorrente e la lunghezza variabile delle risposte limitano il confronto delle latenze.

Il pilot sostiene l'Esito B come candidato di rilascio. Il valore della profondità adattiva su altri carichi resta da misurare. [Dati grezzi](dory-trace/benchmark-fixed.jsonl) · [Report tecnico in inglese](publication/repo/REPORT.md)

## 2 dicembre — Curva AGGREGATA su 3 prompt (same-pass, una soglia globale)

Unione same-pass di 3 prompt (~105 token): `trace3` (bat&ball), `trace_easy`
(capitali), `trace_hard` (serbatoio/frazioni), concatenati in `trace_all.jsonl` e
calibrati senza `--allow-separate-kv`. Fonte: `trace-calibration-real-aggregate.log`.

| tau   | giri medi | match vs 4 giri | giri risparmiati |
|-------|-----------|-----------------|------------------|
| 0.005 | 3.96      | 1.000           | 1.0%             |
| 0.01  | 3.36      | 0.981           | 16.0%            |
| 0.02  | 2.43      | 0.971           | 39.3%            |
| 0.04  | 2.10      | 0.962           | 47.6%            |
| 0.08  | 2.00      | 0.971           | 50.0%            |
| 0.16  | 2.00      | 0.971           | 50.0%            |

**Confronto col preset fisso a 2 giri** (= riga `tau>=0.08`: 2.0 giri, match 0.971, -50%):
- A pari qualità (match ~0.971) l'adattivo **non costa meno**: `tau=0.02` dà lo stesso
  0.971 ma a **2.43 giri** (peggio di 2.0 fissi); `tau=0.08` collassa sul preset-2.
- Per superare 0.971 serve quasi la profondità piena: `tau=0.01` -> 0.981 a 3.36 giri;
  `tau=0.005` -> 1.0 a 3.96 giri. L'ultimo ~3% di match costa ~2 giri in più.
- **Non-monotonia** match(tau) (0.962 a 0.04 < 0.971 a 0.08): il match per-token sul
  prefisso a 4 giri è un **proxy rumoroso**, non una misura di qualità a grana fine.

**Conclusione (onesta, non lusinghiera):** su questo campione, con il proxy per-token,
l'early-exit adattivo **NON batte** un preset fisso a 2 giri; per Dory "2 giri" è un
default forte. Il segnale del singolo prompt-trabocchetto (3.7 giri) si media via
nell'aggregato. Il proxy ha raggiunto il suo limite: la questione "adattivo vs fisso"
si decide **solo** con P-C — generazioni intere, fuori calibrazione, ciascuna con la
propria KV, misurando **accuratezza + tempo/risposta + p95**. Fino a lì, il rilascio
candidato è l'**Esito B** (strumento di misura per scegliere la profondità), non ancora
l'ottimizzazione adattiva (Esito A).
