# Onde acoustique 3D : un stencil à 25 points

Le noyau des codes de modélisation sismique : l'équation des ondes à vitesse variable,

    d2u/dt2 + 2 sigma du/dt = v^2 laplacien(u) + source

discrétisée à l'ordre 8 en espace et à l'ordre 2 en temps. Le laplacien lit 25 points : le centre et quatre voisins de chaque côté le long des trois axes, avec les coefficients `-205/72, 8/5, -1/5, 8/315, -1/560`.

- Grille de 48 x 48 x 40 mailles de 10 m, pas de temps de 1 ms, 150 pas.
- Deux couches : 1500 m/s au-dessus de 200 m, 2500 m/s en dessous.
- Bords absorbants : `sigma` croît comme le carré de la distance dans une couche de 8 mailles.
- Source : ondelette de Ricker de 25 Hz, à 120 m de profondeur au milieu.

Le pas de temps s'écrit en place :

    old = (2 u - (1 - s) old + c2 * lap) / (1 + s),   c2 = (v dt / h)^2,  s = sigma dt

puis `old` et `u` sont échangés par `swap`.

## En Sverd

`ring` est une fonction `[[pure]]` qui rend la somme des six voisins à une distance donnée ; elle est inlinée et la ligne du stencil se lit comme la formule. Le programme est compilé à `-O3`, où le compilateur marque les nids qui s'y prêtent pour l'« unroll and jam ».

## Ce qui est comparé

- `slice` : la coupe verticale `y = milieu` du champ au dernier pas.
- `trace` : le sismogramme d'un récepteur à 100 m de la source.

À `1e-12` près ; ici les quatre versions sont identiques au bit près. Le pic de l'onde directe arrive au récepteur au pas 106, ce que disent la distance, la vitesse et le retard de la source (100 m à 1500 m/s, plus 40 ms).
