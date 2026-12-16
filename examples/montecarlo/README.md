# Monte-Carlo : option asiatique

Prix d'une option d'achat asiatique à moyenne arithmétique. Le cours suit un mouvement brownien géométrique, observé à 16 dates :

    S(k+1) = S(k) * exp((r - sigma^2 / 2) dt + sigma sqrt(dt) Z),   Z ~ N(0, 1)

et le gain actualisé d'une trajectoire est `exp(-r T) * max(moyenne des S(k) - K, 0)`. Le prix est la moyenne des gains, donnée avec son erreur standard. Paramètres : `S0 = K = 100`, `r = 5 %`, `sigma = 20 %`, `T = 1`.

## Tirages

Le programme Sverd prend ses nombres du module `random` de la bibliothèque. Les références écrivent à la main le même générateur, `xoshiro256**` semé par `splitmix64` : les quatre programmes tirent donc les mêmes nombres, ce qui vérifie aussi le module. Un uniforme de [0, 1[ prend les 53 bits de poids fort ; une gaussienne vient de Box-Muller (deux uniformes par gaussienne, la seconde est jetée), le logarithme étant pris de `1 - u`, qui n'est jamais nul.

Fortran n'a pas d'entiers non signés : la référence travaille sur des `integer(int64)` qui ont les mêmes bits, et se compile avec `-fwrapv`.

## Ce qui est comparé

- `draws` : les 16 premières sorties du générateur (graine 42), bit à bit.
- `result` : le prix, l'erreur standard et le nombre de trajectoires, à `1e-12` près.

Ici les quatre versions donnent exactement les mêmes nombres : mêmes tirages, mêmes opérations dans le même ordre, même bibliothèque mathématique.

    main [préfixe] [trajectoires]

La boucle sur les trajectoires est séquentielle : chaque tirage dépend de l'état laissé par le précédent. Une version parallèle donnerait un générateur à chaque trajectoire, `let mut g = r.stream(p);` dans un `parallel for`, et le même prix pour tout nombre de threads ; les références devraient alors écrire `stream` à leur tour, ce que l'exemple ne fait pas.
