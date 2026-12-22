# Protocole de mesure

Ce protocole est le livrable A1 du cadrage (issue #17). Toute mesure qui sert une conclusion du cadrage le suit : les critères 1 à 4 et 8, le maintien ou le retrait d'une passe activée par défaut (A5), une optimisation proposée pour l'être. Une mesure faite autrement peut orienter le travail. Elle ne s'écrit pas dans `bench/results` et ne compte pas dans la décision.

Les seuils des critères sont dans l'issue #17. Ce protocole ne dit que comment obtenir des temps auxquels se fier.

## Machine

- **Une machine physique.** `run.py` relève la virtualisation (`systemd-detect-virt`). Une machine virtualisée est marquée « hors protocole », et on n'en tire aucune conclusion. Une machine louée doit être un serveur nu (*bare metal*), pas une instance partagée.
- **Rien d'autre ne tourne.** Pas de compilation, pas de navigateur, pas d'indexation. La charge moyenne de la dernière minute est relevée à la fin de la passe.
- **Fréquence fixe.** Gouverneur `performance`, boost coupé, fréquence minimale égale à la maximale (la nominale). Sur la machine de développement, `bench-mode` (alias `bench-on`) règle tout cela et `bench-reset` (alias `bench-off`) le défait.
- **Un cœur à soi.** Pour une mesure sur un cœur, le programme est fixé à ce cœur (`taskset`, `BENCH_CPU`), et l'autre thread matériel de ce cœur physique (son jumeau SMT) est éteint.

`run.py` relève ces conditions, les écrit en tête de `RESULTS.md` et marque « hors protocole » ce qui manque : virtualisation, gouverneur, fréquence non fixée, boost, jumeau SMT allumé. Un résultat marqué ainsi ne va pas dans `bench/results`.

## Sur un cœur

- **Une passe est un processus.** Dans une passe, le pilote (`harness/driver.cpp`) calibre le nombre de répétitions pour qu'un échantillon dure au moins 30 ms et garde le meilleur de ses échantillons. Ce minimum écarte les interruptions de l'intérieur de la passe.
- **Cinq passes au moins** par case (`--rounds`, 5 par défaut). Les passes d'une case sont espacées : `run.py` fait le tour de toutes les cases avant de revenir à la première. Ainsi une perturbation passagère touche une passe de plusieurs cases, et non toutes les passes d'une case.
- **On retient la médiane des passes.** La **dispersion** est l'écart entre la passe la plus lente et la plus rapide, rapporté à la médiane. Le CSV garde la médiane (`ns_per_unit`), les extrêmes (`ns_min`, `ns_max`) et le nombre de passes (`runs`). La section « Dispersion » de `RESULTS.md` liste les cases au-delà de 3 %.
- **Au-delà de 3 % de dispersion, on refait la mesure** avant d'en conclure quoi que ce soit, en en cherchant la cause : une tâche de fond, la thermique, une taille de problème qui tombe à la limite d'un cache.

La mini-application (A2) suit les mêmes règles. Une passe est une exécution complète, chronométrée par son propre minuteur sur la boucle en temps, sans les entrées et sorties. Chaque passe vérifie ses résultats contre la référence.

## Sur plusieurs cœurs

- **Nombres de threads :** 1, 2, 4, puis chaque puissance de deux jusqu'au nombre de cœurs physiques, et ce nombre lui-même s'il n'en est pas une. Le SMT est éteint. Une série avec SMT est une série à part, marquée comme telle.
- **Le même placement pour tous :** `OMP_NUM_THREADS=<n> OMP_PROC_BIND=close OMP_PLACES=cores`. Ces variables sont lues par `libomp` (Sverd avec `-fthreads`, flang) comme par `libgomp` (gfortran).
- **La fréquence reste fixée.** Sans cela, le boost favorise les petits nombres de threads et fausse la courbe.
- Pour chaque nombre de threads, on fait cinq passes et on retient la médiane et la dispersion, comme sur un cœur.
- **Les courbes de scaling (A3) donnent le temps, pas seulement l'accélération.** Une accélération se lit par rapport au meilleur temps sur un cœur de toutes les variantes, et non par rapport au temps de la variante elle-même sur un cœur.

## Comparer

- **A est plus rapide que B quand ses passes le sont toutes**, c'est-à-dire quand la plus lente de A est plus rapide que la plus rapide de B. Sinon, les deux sont à égalité dans la marge de la mesure, et on l'écrit ainsi.
- **Les rapports entre variantes sont des rapports de médianes.** Une moyenne sur plusieurs noyaux est géométrique, comme dans `RESULTS.md`.
- **Une passe activée par défaut, ou proposée pour l'être, est mesurée avec et sans elle**, sur le même binaire de `sverdc` et la même machine, dans la même séance. Le reste de la suite doit rester identique, ce qui se vérifie par le code produit (la taille de `.text` et l'assembleur) avant de chronométrer.

## Ce qu'on consigne

- **Les résultats vont dans `bench/results/<date>-<machine>.csv`** : par exemple `2026-12-22-zen3.csv`, `2026-12-22-avx512.csv` ou `2026-12-22-neoverse.csv`. `results.csv` reste le dernier jeu de la machine de développement, celui que `RESULTS.md` présente.
- **`RESULTS.md` est régénéré** et porte les conditions et les versions des compilateurs.
- **Le message du commit qui verse un résultat** donne le commit de `sverdc` mesuré, la machine, et toute option hors du défaut (`--kernels`, `--variants`, `BENCH_CPU`).
- **`bench/ANALYSE.md` lit les résultats.** Une conclusion y renvoie au fichier de résultats d'où elle vient.

Les jeux antérieurs à ce protocole (`results-2026-12-13-avx2.csv`, et `results.csv` jusqu'à son prochain renouvellement) gardent le meilleur de deux passes, sans dispersion. Ils servent de repère, pas de preuve.
