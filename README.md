# dotfiles
Toutes mes configurations pour macOS.

## yabai / skhd / sketchybar

Un environnement de bureau en mosaïque pour macOS 26 (Tahoe), sur Apple Silicon :

- **yabai** place automatiquement les fenêtres en mosaïque (BSP).
- **skhd** fournit les raccourcis clavier.
- **sketchybar** remplace la barre de menus par une barre au style Apple.

### Fonctionnalités

#### Fenêtres (yabai)

- **Mosaïque automatique** : chaque nouvelle fenêtre partage l'espace avec la fenêtre active (à droite ou en dessous).
- **Pas de marges** autour de l'écran et 2 px entre les fenêtres.
- **Les ratios restent** quand on ouvre ou ferme une fenêtre. On rééquilibre à la demande avec `⇧ ⌥ B`.
- **Le focus suit la souris** sans mettre la fenêtre au premier plan.
- **Les fenêtres inactives sont légèrement transparentes** (95 %).
- **Aucune animation** : les fenêtres bougent instantanément.
- **Fenêtres empilées** : plusieurs fenêtres peuvent partager la même place, on passe de l'une à l'autre avec `⌥ J` / `⌥ K`.
- **Apps flottantes** (hors mosaïque) : Réglages Système, Calculette, Moniteur d'activité, Finder, QuickTime Player, FaceTime.
- **Discord** s'ouvre toujours sur l'espace 6.
- **Espaces** : les espaces 1 à 8 sont permanents. On peut en créer deux de plus (9 et 10, gérés par la barre et les raccourcis), et seuls ceux-là peuvent être supprimés.
- **Deuxième écran** : dès qu'il est branché, les espaces 9 et 10 y sont créés (ou y sont déplacés s'ils existaient déjà sur l'écran principal). Les espaces 1 à 8 restent sur l'écran principal.

#### Barre (sketchybar)

La barre a un fond sombre translucide et flouté, comme la barre de menus de macOS 26 avec « Afficher l'arrière-plan de la barre des menus ». Avec deux écrans, chaque barre n'affiche que les espaces de son écran. La barre de menus de macOS reste masquée automatiquement et glisse par-dessus quand la souris touche le haut de l'écran. Souris collée en haut de l'écran (3 px), elle apparaît partout, espaces compris, et reste utilisable (menus de l'app, réglages) jusqu'à ce que la souris sorte de la barre. Pour changer d'espace, on arrive sur les espaces par le bas, sans toucher le bord : `bar_events` garde alors la barre de macOS transparente à cet endroit, et les clics vont aux espaces. Un espace change dès l'appui sur le bouton, comme les menus de macOS, et pas au relâchement.

De gauche à droite :

| Élément | Affichage | Clic |
|---|---|---|
| Pomme | Logo Apple | Ouvre le vrai menu Apple |
| Espaces | Un segment par espace : son numéro et les icônes des apps ouvertes dessus (5 au plus, puis `+n`). L'espace actif est surligné, et l'app au premier plan est marquée d'un petit point sous son icône, comme dans le Dock. | Va sur l'espace. Clic sur une icône : va directement sur cette fenêtre. Molette sur les espaces : espace précédent / suivant. Clic droit sur l'espace 9 ou 10 : le supprime. |
| App active | Nom de l'app au premier plan, en gras | Ouvre le menu de l'app |
| Batterie | Pourcentage dans l'icône comme sur macOS 26 : éclair sur secteur tant que la batterie n'est pas chargée (même quand la recharge optimisée la met en pause), prise une fois chargée, jaune en mode économie d'énergie, rouge sous 20 % | Menu Batterie : charge, source d'alimentation, autonomie ou temps de charge restant, lien vers les réglages |
| Wi-Fi | État de la connexion | Menu Wi-Fi : interrupteur, réseau ou partage de connexion, adresse IP, routeur, sécurité |
| Son | Volume, ou icône des AirPods / HomePod connectés | Menu Son : curseur de volume et choix de la sortie audio. Molette : volume (`⌃` + molette pour un réglage fin). Clic droit : réglages Son. |
| Horloge | Date et heure (`Sat Oct 31  15:20`) | Ouvre Calendrier |

- **Mises à jour en temps réel** : l'horloge change à la seconde 00 de chaque minute, la batterie dès que macOS signale un changement. Rien n'est interrogé en boucle, la barre ne consomme presque rien au repos.
- **Icônes des apps** : elles apparaissent et disparaissent dès qu'une fenêtre s'ouvre, se ferme, est réduite ou change d'espace.
- **Menus Son, Wi-Fi et Batterie** : au style des menus macOS, ils suivent le thème clair ou sombre du système et se ferment quand la souris quitte la barre.

### Raccourcis clavier

`⌥` = Option, `⇧` = Maj, `⌃` = Contrôle. Les directions suivent Vim : `H` gauche, `J` bas, `K` haut, `L` droite.

#### Fenêtres

| Raccourci | Action |
|---|---|
| `⌥ H` / `⌥ L` | Fenêtre à gauche / à droite (passe à l'écran voisin au bord) |
| `⌥ J` / `⌥ K` | Fenêtre suivante / précédente dans la pile, sinon fenêtre en bas / en haut |
| `⇧ ⌥ H J K L` | Échange la fenêtre avec sa voisine |
| `⌃ ⌥ H J K L` | Redimensionne la fenêtre (40 px) |
| `⌃ ⇧ ⌥ H J K L` | Empile la fenêtre sur sa voisine |
| `⌃ ⇧ ⌥ U` | Sort la fenêtre de la pile |
| `⇧ ⌥ F` | Plein écran (en gardant la barre) |
| `⇧ ⌥ Espace` | Fait flotter la fenêtre au centre de l'écran, ou la remet dans la mosaïque |
| `⌥ Q` | Ferme la fenêtre |

Avec la souris, en maintenant `⌥` :

- **Clic gauche et glisser** : déplace la fenêtre. La lâcher sur une autre fenêtre les échange.
- **Clic droit et glisser** : redimensionne la fenêtre.

#### Disposition

| Raccourci | Action |
|---|---|
| `⇧ ⌥ B` | Rééquilibre les fenêtres de l'espace |
| `⇧ ⌥ Y` / `⇧ ⌥ X` | Retourne la disposition horizontalement / verticalement |

#### Espaces

| Raccourci | Action |
|---|---|
| `⌥ 1` … `⌥ 9`, `⌥ 0` | Va sur l'espace 1 à 10. Rappuyer sur le même chiffre revient à l'espace précédent. Si l'espace est sur l'autre écran que la souris, la souris y va aussi (sur la fenêtre active, sinon au centre de l'écran) ; sur le même écran, elle ne bouge pas. |
| `⇧ ⌥ 1` … `⇧ ⌥ 0` | Envoie la fenêtre sur l'espace 1 à 10 |
| `⇧ ⌥ →` / `⇧ ⌥ ←` | Envoie la fenêtre sur l'espace suivant / précédent |
| `⇧ ⌥ N` | Crée un espace |
| `⇧ ⌥ D` | Supprime l'espace actif (9 ou 10 uniquement) |

#### Apps et système

| Raccourci | Action |
|---|---|
| `⌥ B` | Nouvelle fenêtre Google Chrome |
| `⌥ T` | Nouvelle fenêtre Terminal |
| `⌃ ⇧ ⌥ R` | Recharge yabai, sketchybar et skhd |

### Installation

Dépendances :

```sh
brew install asmvik/formulae/yabai asmvik/formulae/skhd
brew install FelixKratz/formulae/sketchybar lua jq switchaudio-osx
brew install --cask sf-symbols font-sf-pro font-sketchybar-app-font

# SbarLua (Lua module for sketchybar, installed in ~/.local/share/sketchybar_lua)
(git clone https://github.com/FelixKratz/SbarLua.git /tmp/SbarLua && cd /tmp/SbarLua && make install && rm -rf /tmp/SbarLua)
```

SbarLua est à recompiler (même commande) après une mise à jour de Lua qui change de version majeure (`brew upgrade lua`, par exemple 5.4 → 5.5) : un module compilé pour l'ancienne version fait planter Lua au chargement, et la barre reste vide.

Les petits programmes de sketchybar (`menus` pour les menus Apple et des apps, `bar_events` pour l'horloge et la batterie, `volume` pour lire le volume, `battery_icon` pour dessiner la batterie, `app_icon` pour trouver l'icône de chaque app) et celui de yabai (`warp_mouse`, qui déplace la souris d'un écran à l'autre) sont compilés au démarrage. Il faut donc les Xcode Command Line Tools.

sketchybar est recompilé avec un correctif (`sketchybar/patches/`) : sans lui, il détruit et recrée toute la barre à chaque sortie de veille et à chaque déverrouillage. Le script recompile la version installée par Homebrew et la remplace. Il est à relancer après chaque `brew upgrade sketchybar` (annulation : `brew reinstall sketchybar`) :

```sh
~/.config/sketchybar/patches/install.sh
```

Sur macOS 27, yabai est recompilé avec un correctif (`yabai/patches/`), car la version officielle ne gère pas encore le scripting addition sur ce système. Sans le correctif, changer, créer, supprimer ou déplacer un espace ne fait rien. Le correctif ajoute les motifs du Dock de macOS 27 et passe par SkyLight pour réordonner les espaces, puisque WindowManager gère désormais leur ordre. Le script recompile yabai au commit indiqué dans `install.sh`, remplace le binaire Homebrew, désinstalle l'ancien scripting addition et met à jour la règle sudoers. Il est à relancer après chaque `brew upgrade yabai` (annulation : `brew reinstall yabai` puis `sudo yabai --uninstall-sa`) :

```sh
~/.config/yabai/patches/install.sh
```

Le scripting addition de yabai demande de désactiver SIP en partie, et une règle sudoers liée au sha256 du binaire. Elle est à régénérer après chaque `brew upgrade yabai` :

```sh
echo "$(whoami) ALL=(root) NOPASSWD: sha256:$(shasum -a 256 $(which yabai) | cut -d " " -f 1) $(which yabai) --load-sa" | sudo tee /private/etc/sudoers.d/yabai
```

Après une mise à jour, yabai doit aussi être autorisé de nouveau dans Réglages Système → Confidentialité et sécurité → Accessibilité : retirer l'entrée avec « − » puis la rajouter avec « + », la case cochée ne suffit pas. Pour relancer yabai ensuite, `launchctl kickstart -k gui/$(id -u)/com.asmvik.yabai` est plus fiable que `yabai --restart-service`.

Avec un deuxième écran, il faut régler Réglages Système → Bureau et Dock → « Cliquer sur le fond d'écran pour afficher le bureau » sur « Uniquement dans Stage Manager ». Pour activer un écran sans fenêtre, yabai clique au centre du fond d'écran : avec le réglage par défaut, ce clic écarte toutes les fenêtres, et yabai refuse ensuite tout changement d'espace tant qu'on n'a pas recliqué sur le fond d'écran.

### Compatibilité

Testé sur macOS 26.5 avec yabai 7.1.25 et sketchybar 2.24.1, et sur macOS 27.2.1 avec yabai compilé depuis `yabai/patches/`, sur un et deux écrans.
