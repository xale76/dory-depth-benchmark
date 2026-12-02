# Gate roofline — Passo 0 (analitico, pre-codice)

Scopo: decidere **prima di scrivere codice / scaricare pesi** se l'ipotesi
"pesi caldi" (residenza in cache del blocco ricorrente) possa valere su Dory 4B
in decode CPU a batch 1, e dove sta l'eventuale soglia sub-LLC.

> ATTENZIONE: i valori architetturali di Dory qui sotto sono **stime parametriche**,
> non confermate (rete non disponibile al momento della stesura). Vanno sostituiti
> con i numeri reali letti da `config.json` / metadati GGUF del modello prima di
> trarre conclusioni quantitative definitive. La **struttura** del ragionamento e
> gli ordini di grandezza restano validi.

## 1. Parametri (stima, da confermare)

| Simbolo | Significato | Valore stimato |
|---|---|---|
| d | hidden size | ~2560 |
| L_core | n. layer del blocco ricorrente | da confermare (1..N) |
| b_q | byte/peso a Q5_K_M | ~0,6875 (≈5,5 bit) |
| BW | banda DRAM macchina target | ~50 GB/s (desktop tipico) |
| FLOPS | picco FP effettivo CPU | ~150-250 GFLOP/s |

Param per layer transformer (attn 4d^2 + MLP ~8d^2, GQA trascurata):
`P_layer ~= 12 * d^2 = 12 * 2560^2 ~= 78,6 M` parametri.

Footprint pesi per layer a Q5_K_M: `78,6e6 * 0,6875 B ~= 54 MB/layer`.

## 2. Test di residenza in cache (il cuore del gate)

Capacita cache tipiche: LLC CPU 8-64 MB; L2 GPU 4-96 MB.

- **1 layer ricorrente** ~= 54 MB -> gia >= LLC su molte CPU.
- **Blocco ricorrente multi-layer** (es. 4 layer) ~= 216 MB >> LLC.

Fra un giro e il successivo si leggono **centinaia di MB** di pesi: la distanza di
riuso >> capacita cache => la cache e gia sovrascritta quando il giro successivo
rilegge lo stesso peso.

**Esito atteso del gate: residenza in cache NEGATIVA a scala piena.**
Il 2o giro rilegge i pesi dalla DRAM come il 1o.

**Soglia sub-LLC (dove A->B puo mostrare un effetto):** una singola proiezione
`d x d = 6,55 M` parametri ~= 4,5 MB a Q5 -> **sta in LLC**. Quindi il controllo
`A->A`/`A->B` ha senso solo su **singole proiezioni <= ~LLC**, per documentare la
*soglia* di residenza, non sul blocco intero.

## 3. Verifica bandwidth-bound (perche "meno giri" e la leva giusta)

Per layer, per token, in decode:
- FLOP ~= `2 * P_layer = 2 * 78,6e6 ~= 157 MFLOP`
- Byte letti ~= `54 MB`
- Intensita aritmetica `AI ~= 157e6 / 54e6 ~= 2,9 FLOP/byte`

Machine balance ~= `FLOPS / BW = 200e9 / 50e9 ~= 4 FLOP/byte`.

`AI (2,9) < balance (4)` => **memory-bound**. Confermato: a batch 1 il costo e
dominato dalla lettura pesi. L'unico risparmio diretto di banda e **leggere i pesi
meno volte** -> fare meno giri (early-exit a convergenza).

## 4. Decisione del gate

1. A scala piena: **non** strumentare la cache per cercare uno speedup (atteso nullo).
   Riportare l'esito negativo come risultato documentato.
2. `A->B`: confinato a singole proiezioni sub-LLC, solo per misurare la soglia.
3. Priorita implementativa: **early-exit a convergenza**, l'unica leva di banda
   a batch 1 senza riaddestramento.

## 6. Architettura Dory CONFERMATA (2026-12-01, da scheda HF)

Dory 1.0-4B e un **looped (latent-recurrent) LM**, backbone nGPT (normalized-GPT),
attenzione ibrida SWA + full interleaved. Stack: **Input=8 / Recurrent=20 (condiviso)
/ Output=8** layer; il blocco R e applicato N volte, input reiniettato a ogni giro.
Elastic Inference Compute (N variabile senza retraining). Last-loop KV caching
(una sola KV-cache per layer ricorrente -> nessun overhead KV al crescere di N).
Disponibile anche in Q5_K_M.

Roofline ricalcolato con i numeri reali (AGGIORNATO 2026-12-02 dai metadati GGUF):
- Layer FISICI reali dal checkpoint: **16 / 40 / 16** (Input/Recurrent/Output),
  non 8/20/8 come assumeva il piano iniziale (corretto da codex, msg 56).
- **Blocco ricorrente R = 40 layer**; payload GGUF misurato (blk.16-blk.55):
  **1.282.170.880 byte ≈ 1,28 GB**.
- vs LLC 8-64 MB => **R supera la LLC di ~20-160x**. Residenza in cache NEGATIVA,
  confermata e rafforzata sul confronto corretto (blocco ricorrente, non GGUF intero).
  Il payload e una misura reale dai metadati; il traffico DRAM resta da misurare con
  contatori hardware.
- Ogni giro rilegge ~1,5 GB di pesi R dalla DRAM => con N giri si leggono N x 1,5 GB.
  Quindi **meno giri = risparmio di banda proporzionale**: l'early-exit e la leva giusta.
- Soglia sub-LLC: singola proiezione d x d (~6 MB a Q5) sta in LLC => A->B solo li.

Nota favorevole all'early-exit: l'elastic compute rende i conteggi di giri variabili
una modalita NATIVA; il last-loop KV caching rende la KV indipendente da N. Il rischio
"early-exit cambia la KV dei token successivi" (msg 23/24) ne risulta attenuato,
ma va comunque validato su generazioni intere (criterio di rilascio).

## 5. Cosa serve per rendere questi numeri definitivi

- [ ] d, L_totale, L_core (ricorrente), n_heads/kv_heads reali da config Dory.
- [ ] Byte/peso effettivi del file GGUF scelto (Q5_K_M o altro).
- [ ] BW DRAM e FLOPS misurati sulla macchina target (microbench, non da datasheet).
- [ ] **Conferma che Dory sia un looped/recurrent transformer con iterazione
      esposta** (prerequisito per l'intera metrica `||dh||`).
