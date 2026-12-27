+++
title = "Langages"
summary = "Quels fichiers xstyle vérifie, et quelles règles chaque langage reçoit."
section = "reference"
order = 3
keywords = "langages fichiers extensions cpp c asm nasm assembleur gas python shell rust lua javascript typescript cmake makefile yaml json markdown templates"
+++

## Fichiers et règles {#files}

| Langage | Fichiers | Règles |
|---|---|---|
| C++ | `.cpp .cc .cxx .hpp .hh .hxx .ipp .tpp .inl .h` | génériques + `CPP-*` + `LU-*` ([libutils installée et utilisée](page:libutils-rules#when)) |
| C | `.c` (+ [les headers C](#special)) | génériques + `C-*` : les règles de mise en page partagées avec le C++ sous leur propre code `C-`, puis les règles du C (noms, typedef, `NULL`, one-liners, pointeurs vérifiés, longueur, imbrication) |
| Assembleur (NASM x86-64) | `.asm .nasm .s .S` | génériques + `ASM-*` (un fichier GAS, AT&T ou `.intel_syntax` : `ASM-HEADER` et les génériques seulement) |
| Rust | `.rs` | génériques + `RS-*` |
| Python | `.py` | génériques + `PY-*` |
| Shell | `.sh .bash` | génériques + `SH-*` |
| Lua, JS / TS, CMake | `.lua`, `.js .mjs .ts .tsx .jsx`, `CMakeLists.txt .cmake` | génériques (+ `CMAKE-*` pour CMake) |
| Makefile, YAML | `Makefile .mk`, `.yml .yaml` | génériques (pas d'indentation par 4, tabulations des recettes Makefile permises) |
| JSON, Markdown | `.json`, `.md` | génériques (Markdown : espaces en fin de ligne permis) |

Tout autre fichier est ignoré quand un dossier est parcouru ; donné explicitement, il reçoit les règles génériques de base. `-l cpp,c,asm,py,sh,rs,lua,js,cmake,make,yaml,json,md` garde certains langages, `-t` seulement le plus présent.

## Cas particuliers {#special}

- **Headers C** : un `.h` est du C quand tout le projet (sa racine git, sinon le dossier de travail) a des sources C ou assembleur et aucune C++ hors de ses `tests/` (`test/`), même quand le header est vérifié seul. Dans tout autre projet, il est du C quand il est écrit pour le C : un `typedef struct` / `enum` / `union` ou un test de `__cplusplus`, et pas de C++ (`namespace`, `class`, `template`, `::`...) hors de ses parties `#ifdef __cplusplus`.
- **Résultat ignoré** (`CPP-UNCHECKED-RETURN` / `C-UNCHECKED-RETURN`) : les fonctions libres déclarées dans le projet sont lues dans ses sources une fois par lancement, plus une liste libc / POSIX ; `(void)f(x);` ignore un résultat volontairement.
- **Assembleur** : un label de boucle (`.loop`, cible d'un saut arrière) est au niveau de son code, son corps un niveau plus loin jusqu'à son dernier saut arrière ; un autre label local (`.exit`) est un niveau moins loin que le code autour. Une fonction est un label de code qui n'est pas seulement une cible de saut. La pile est suivie chemin par chemin depuis l'entrée de chaque fonction : `ASM-STACK-ALIGN` à chaque `call`, `ASM-STACK-RESTORE` / `ASM-CALLEE-SAVED` à chaque `ret` ; `ASM-FRAME` ne signale qu'un `ret` atteint par un chemin avec `rbp` encore empilé (les sauts des macros suivis aussi). Les macros et constantes des fichiers `%include` sont aussi développées (une macro du fichier qui en utilise une incluse) : le fichier est cherché à côté du fichier qui l'inclut, puis dans chaque dossier depuis le fichier vérifié jusqu'à la racine de son dépôt, avec ses sous-dossiers `include/`, `include/*/` et `inc/`. Les éléments sous un label de données (une table) sont à son niveau ou un de plus, tous comme le premier. Un commentaire seul sur sa ligne garde son indentation. Commentaires de fin de ligne : les lignes dont le `;` est sur la colonne d'une autre ligne du bloc sont gardées (déjà alignées ensemble), les autres lignes consécutives sont alignées entre elles ou rejoignent les lignes déjà alignées juste avant / après, seulement quand 3 lignes ou plus finissent sur la colonne (2 lignes ne valent pas un déplacement) ; la sévérité vient des espaces laissés devant un `;` déplacé une fois aligné : jusqu'à 3 minor, 4-5 negligible, 6 ou plus non signalé (un autre groupe voulu) ; l'aperçu montre tout le bloc une fois aligné. Noms : un `_` au début / à la fin est permis, `%define` / `%assign` / `%macro` en snake_case ou UPPER_SNAKE, `equ` en UPPER_SNAKE. Alignement des données (`ASM-DATA-ALIGN`) : l'offset de chaque donnée est compté depuis le début de sa section (chaînes, `times N`, `resX N` avec les constantes évaluées ; une instruction, une macro ou un `%if` le rend inconnu jusqu'au prochain `align`), une donnée doit commencer sur un multiple de sa taille (`dw` 2, `dd` 4, `dq` 8, `dt` / `do` 16, `dy` 32, `dz` 64) et sa section être alignée sur autant : NASM donne 16 à `.text`, 4 à `.data` / `.rodata` / `.bss` / `.tdata` / `.tbss`, 8 aux `*_array`, 1 à tout autre nom, et relève une section à son plus grand `align` / `alignb`. Une réservation de 2 à 8 octets (`resX`, `times`) doit tenir dans un bloc de 8 octets (`ASM-DATA-STRADDLE` : `resb 7` puis `resb 2`), sa section alignée sur 8 quand elle pourrait sinon le dépasser ; les deux règles proposent le premier ordre des labels de la section (8 au plus) sans remplissage (`reorder .bss: x, z, y`). `global nom:data N` doit valoir les octets réservés après `nom` (`ASM-DATA-SIZE`) et une valeur de `db` / `dw` / `dd` tenir dans son unité (`ASM-DATA-OVERFLOW`).
- **Tests Rust** : le module `#[cfg(test)]`, `tests/`, `benches/` et `examples/` peuvent faire `unwrap` et `panic`.
- **Templates** : un fichier avec des placeholders `{{NAME}}` n'est pas encore du code valide, seules les règles génériques y sont vérifiées.
- **Chemins ignorés** : dossiers cachés, `build*`, `cmake-build-*`, `third_party`, `extern`, `vendor`, `node_modules` et les fichiers `generated_*` ; `-e` en ajoute.

Les règles de chaque famille sont dans [les règles](page:rules#generic).
