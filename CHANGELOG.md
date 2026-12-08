# Journal des demandes

Une entrée par tour de travail : ce qui a été demandé, ce qui a été fait, et les écarts éventuels. Les entrées les plus récentes sont en bas.

## 2026-12-08

### Tour 1

**Demandé** : « voici le plan pour ce repo » (document de conception v0.3 collé, sans autre consigne).

**Fait** :
- Constat : dépôt vide, aucune toolchain installée (LLVM, clang, cmake, gfortran, flang).
- Deux questions posées. Réponses : déposer le plan seulement ; base des indices = 0.
- `docs/PLAN.md` : copie du document v0.3.
- `README.md` et `CLAUDE.md` créés.

**Écarts** : `docs/PLAN.md` diffère du texte collé sur trois lignes, pour acter la base 0 (D17, §13.1, ligne finale).

### Tour 2

**Demandé** : avant de committer sur main, deux règles : (1) ne jamais mentionner `Co-Authored-By` ; (2) tenir un changelog entre ce qui est demandé et ce qui est fait, à chaque tour.

**Fait** :
- Les deux règles sont inscrites dans `CLAUDE.md`.
- Ce fichier `CHANGELOG.md` est créé, avec le tour 1 reconstitué.
- Les quatre fichiers (`docs/PLAN.md`, `README.md`, `CLAUDE.md`, `CHANGELOG.md`) sont indexés (`git add`).

**Écarts** : le commit sur `main` n'est pas fait. Git l'a refusé : aucune identité (`user.name`, `user.email`) n'est configurée sur cette machine.

### Tour 3

**Demandé** : « utilise gh » (pour l'identité git manquante au tour 2).

**Fait** :
- Identité lue via `gh api user` : compte `JeWaVe`, nom « Portalez Régis », pas d'e-mail public.
- `git config` local au dépôt : ce nom, et l'adresse noreply GitHub du compte (`11440561+JeWaVe@users.noreply.github.com`).
- Commit sur `main` des quatre fichiers, sans ligne `Co-Authored-By`.

**Écarts** : l'e-mail du commit est l'adresse noreply GitHub, pas l'adresse protonmail du commit initial (gh ne l'expose pas). Rien n'est poussé.

### Tour 4

**Demandé** : « Que dois-je installer ? »

**Fait** :
- Inventaire de la machine : Ubuntu 26.04 x86-64, 6 cœurs, 11 Go de RAM, 25 Go libres ; gcc, g++ et python3 présents.
- Vérification des paquets disponibles : LLVM 22 au plus dans les dépôts Ubuntu, pas de LLVM 23 ni de Chapel.
- Liste des installations donnée en réponse (toolchain LLVM 23 via apt.llvm.org, outils de build, gfortran, puis Mojo et Chapel pour le critère D).

**Écarts** : rien n'est installé (sudo requis, à lancer par l'auteur). La disponibilité de LLVM 23 sur apt.llvm.org pour Ubuntu 26.04 n'a pas été vérifiée.

### Tour 5

**Demandé** : « 1 et 2 sont installés » (outils de build et LLVM 23).

**Fait** :
- Installation vérifiée : cmake 4.2.3, ninja, gfortran 15.2, hyperfine, perf ; LLVM 23.1.8 avec clang, opt, llc, flang, lld, FileCheck, lit, clang-format, Polly, libomp, `llvm-23-dev`, `libclang-23-dev`.
- Essais à blanc réussis : C++ `-O3 -march=native -fopenmp` (boucle vectorisée), `opt -passes=verify`, Polly, flang, gfortran, lit avec FileCheck.
- Processeur du VPS : AVX2 et FMA, pas d'AVX-512.

**Écarts** : aucun. Mojo et Chapel (étape 3) restent à installer, au moment des variantes 6 et 7.
