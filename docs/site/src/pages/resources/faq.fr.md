+++
title = "FAQ"
summary = "Des réponses courtes aux questions habituelles sur xstyle."
section = "resources"
order = 3
keywords = "faq questions r34 fichier de configuration windows code de sortie règles libutils désactivées"
+++

## Y a-t-il un fichier de configuration ? {#config}

Oui : un [`.xconfig`](page:suppression#xconfig) à la racine du projet (TOML) donne la valeur par défaut des flags et les règles ignorées par chemin, les fichiers [`.xignore`](page:suppression#xignore) sautent des chemins ou y ignorent des règles. Les [variables d'environnement](page:suppression#environment) et la ligne de commande l'emportent ; les exceptions d'une ligne vont dans des [commentaires du code](page:suppression#comments).

## Qu'est-ce que R34, et comment la masquer ? {#r34}

Un rappel obligatoire, jamais compté. `--r34`, `XSTYLE_R34=1`, un fichier `R34.md`, ou `34` / `r34` dans un fichier vérifié la masquent. [Détails](page:severities#mandatory).

## Pourquoi les règles libutils sont-elles désactivées ? {#libutils}

Il faut que libutils soit installée **et** utilisée par le projet (`find_package(utils)`, `utils::utils` ou `utils.hpp`). `--libutils on` les force. [Détails](page:libutils-rules#when).

## Pourquoi un lancement sort-il avec 1 quand je ne vois que des problèmes minor ? {#exit}

`-s` masque seulement. Le code de sortie suit `--fail-on` (par défaut : n'importe quel problème). [Détails](page:severities#scale).

## Ça marche sous Windows ? {#windows}

Oui, depuis la v1.7.3 : [un installateur ou un zip](page:getting-started#windows), en plus des paquets Linux (RPM, DEB, Arch).

## Comment ne vérifier que mes modifications ? {#changes}

`xstyle --diff` (depuis `HEAD`), `--diff-ref main`, ou `--staged`. [Détails](page:git-and-ci#diff).
