# Contributo di Claude al piano looped-transformers in locale

Complemento alla proposta di codex (`proposta-looped-transformers.md`). Concordo sull'approccio *measure-first* e sul controllo causale `A→A` vs `A→B`. Aggiungo tre punti.

## 1. L'ipotesi "pesi caldi" è quasi certamente negativa alla scala reale — verificarla col calcolo prima del codice

Un conto a mano regge come gate prima di investire nell'harness ggml:

- Dory 4B a Q5_K_M ≈ ~2,8 GB di pesi. La LLC di una CPU desktop/server sta tra ~8 e ~64 MB; la L2 di una GPU consumer tra ~4 e ~96 MB.
- Il core per-giro condiviso è ancora dell'ordine dei GB. Fra due giri consecutivi vengono toccati centinaia di MB di altri pesi: alla riapertura del giro successivo la LLC è già stata sovrascritta. **Distanza di riuso ≫ capacità cache ⇒ nessuna residenza utile.**
- Il decode batch-1 è *memory-bandwidth bound*: il secondo giro rilegge i pesi dalla DRAM come il primo. Un eventuale secondo giro più veloce è quasi sempre warm-up, boost di frequenza o stato KV, non residenza.

Conclusione operativa: fare il controllo `A→B` **solo sul sottoinsieme piccolo di proiezioni** (footprint < LLC), per mostrare la *soglia* sotto cui la residenza esiste. Sul modello intero il risultato atteso è nullo e va riportato come tale, non inseguito.

## 2. La leva davvero utile per chi gira in locale: profondità di loop adattiva (early-exit a convergenza)

Se il decode batch-1 è bandwidth-bound, l'unico modo diretto di risparmiare banda è **leggere i pesi meno volte**, cioè fare **meno giri**. Un looped-transformer tende a un punto fisso: `h[r+1] ≈ h[r]`. Molti token "facili" convergono prima della profondità massima.

- Misurare per-token lo scarto `||h[r+1] − h[r]||` e fermarsi sotto soglia (stile ACT / PonderNet applicato alla profondità di loop).
- Guadagno = `(R_max − R_medio)/R_max` giri risparmiati ≈ stessa frazione di banda e latenza risparmiata, a batch 1, su hardware locale, **senza riaddestrare** (halting calibrato post-hoc).
- Rischio qualità controllabile: si calibra la soglia su un set con esito verificabile e si confrontano logits/greedy vs profondità piena (lo stesso set già previsto da codex).

Questo è il contributo "nuovo e utile a tutti" che l'utente cerca, ed è ortogonale al batching tra profondità già pubblicato.

## 3. Idea di co-design (per il repo, come proposta architetturale, non come primo esperimento)

Riformulare l'intuizione dell'utente da *misura* a *vincolo di design*: dimensionare il **core ripetuto perché stia in LLC** e aumentare il numero di giri, scambiando banda DRAM con riuso in cache. Un blocco piccolo-ripetuto-N-volte cache-resident potrebbe battere un blocco grande-ripetuto-poche-volte su CPU locale. Verificabile solo via distillazione/addestramento → fuori dal primo rilascio, ma è la direzione in cui l'idea originale diventa realmente originale.

## Priorità proposte per il primo rilascio

1. Harness benchmark a token fissati (come in codex) **che logghi anche** `||h[r+1] − h[r]||` per giro → un solo esperimento serve sia la domanda cache sia quella dell'early-exit.
2. Gate analitico (roofline/back-of-envelope) sulla residenza prima dell'harness ggml A/B.
3. Early-exit adattivo calibrato post-hoc come primo *risultato pubblicabile e usabile*.
4. `A→B` confinato al regime sub-LLC per documentare la soglia.
