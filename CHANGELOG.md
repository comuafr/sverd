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
