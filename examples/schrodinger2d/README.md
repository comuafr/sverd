# Schrödinger 2D : un stencil sur des complexes

Un paquet d'onde gaussien avance vers un mur percé de deux fentes. L'équation, en unités où `hbar = m = 1` :

    i d(psi)/dt = H psi,    H = -1/2 laplacien + V

Le laplacien est le stencil à cinq points (pas d'espace 1), sur une grille de 96 x 64 dont les bords restent nuls. Le temps avance à saute-mouton :

    psi(t + dt) = psi(t - dt) - 2 i dt H psi(t)

après un premier pas d'Euler. Le schéma est explicite et stable pour `dt = 0.2` ; il conserve la norme à quelques millièmes près. Le mur (`V = 1`, trois mailles d'épaisseur en `x = 56`) a deux fentes de six mailles.

## En Sverd

`psi` est un tableau de `Complex` (`../common/cplx.sverd`), un struct du programme avec ses opérateurs : la ligne du stencil s'écrit comme la formule. Le type `complex<f64>` du plan n'est pas encore dans le compilateur.

Deux tableaux suffisent : le nouveau `psi` est écrit à la place de l'ancien, puis les deux vues sont échangées par `swap`. Le compilateur sait que deux vues échangées ne se recouvrent toujours pas, et accepte l'appel sans `unsafe`. Une rotation de trois vues (ancien, courant, nouveau) est refusée : les garde-fous ne suivent pas trois vues qui tournent, il faudrait un bloc `unsafe`.

`step` est un mot réservé (le pas d'un intervalle) : la fonction s'appelle `advance`.

## Ce qui est comparé

- `density` : `|psi|^2` au bout de 200 pas.
- `norm` : la somme de `|psi|^2` tous les dix pas.

À `1e-12` près ; ici l'écart est de `1e-15`. Les références utilisent le type complexe de leur langage (`double complex`, `std::complex<double>`, `complex(real64)`), dont la multiplication n'arrondit pas tout à fait comme la formule directe.

Le programme affiche aussi la part de la probabilité passée derrière le mur (19 %).
