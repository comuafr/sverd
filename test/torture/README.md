# Suite de torture

À la manière de `gcc.c-torture` : de petits programmes qui se vérifient eux-mêmes, compilés avec chaque jeu d'options de `torture_format.py` (`-O0`, `-O0 -fno-checks`, `-O1`, `-O2`, `-O2 -fchecks -g`, `-O3`, `-O3 -march=native`). Aucune ligne `RUN` : le format de test est dans `torture_format.py`.

- `execute/*.sverd` : le programme compile avec chaque jeu d'options, rend 0, et écrit la même chose partout. Il rend un code non nul différent pour chaque vérification qui échoue. Des lignes `// stdout: texte` donnent, si on veut, la sortie attendue, ligne par ligne.
- `modules/<cas>/main.sverd` : pareil, avec les modules du même dossier ; chaque jeu d'options tourne aussi avec `--build-dir`.
- `reject/*.sverd` : le compilateur refuse le programme avec le statut 1, sans planter, et son message contient le texte de chaque ligne `// error: texte`.
- `panic/*.sverd` : le programme compile avec chaque jeu d'options qui garde les contrôles debug (`-O0`, `-O1 -fchecks`, `-O2 -fchecks`, `-O3 -fchecks -march=native`), s'arrête sur un panic, et son message contient le texte de chaque ligne `// panic: texte` (le message, et si on veut `fichier.sverd:ligne:colonne`).

Un test ne dépend ni de la machine, ni de l'heure, ni d'un comportement que le langage ne définit pas (un débordement d'entier signé est un panic avec les contrôles, et n'est pas défini sans eux).

```bash
lit-23 -q test/torture            # toute la suite
lit-23 -v test/torture/execute/nom.sverd
```
