# Transformée de Radon : le scanner

Un scanner mesure, pour chaque angle et chaque détecteur, l'intégrale de la densité le long d'un rayon : c'est la transformée de Radon de la coupe. Le programme fait le chemin aller et retour sur le fantôme de Shepp-Logan (dix ellipses, 64 x 64).

1. **Projection** : 90 angles de 0 à pi, 95 détecteurs espacés d'une maille. Le long de chaque rayon l'image est lue tous les pas d'une maille, par interpolation bilinéaire. Le résultat est le sinogramme.
2. **Filtre rampe** : chaque projection est convoluée avec le filtre de Ram-Lak, donné en espace (`h(0) = 1/4`, `h(n) = -1/(pi n)^2` pour `n` impair, 0 sinon). Sverd le fait par FFT, avec le module `fft` de la bibliothèque (longueur 192, les projections complétées par des zéros) ; les références font la convolution directe. Les deux doivent donner la même image, ce qui vérifie aussi le module.
3. **Rétroprojection** : chaque maille reçoit de chaque angle la valeur filtrée là où elle se projette, interpolée entre deux détecteurs.

## En Sverd

Les trois étapes sont des `parallel for` (sur les angles, puis sur les mailles) dont la somme intérieure est un `reduce(+: acc) for` : le compilateur vérifie que le corps n'écrit rien de partagé, et peut réordonner la somme. `sample` est `[[pure]]`. Sans `-fthreads` le programme reste séquentiel ; l'annotation dit seulement que les tours sont indépendants.

## Ce qui est comparé

`phantom`, `sinogram` et `reconstruction`, à `1e-12` près. Le fantôme et le sinogramme sont identiques au bit près ; la reconstruction diffère de quelques `1e-15`, le filtre n'étant pas calculé de la même façon.

Le programme affiche deux contrôles : la somme d'une projection vaut la masse de l'image (exactement à l'angle 0, à 0,5 % près à 45 degrés, où les rayons coupent la grille en biais), et l'écart quadratique entre la reconstruction et le fantôme (0,09, dominé par les bords nets des ellipses, à cette résolution).
