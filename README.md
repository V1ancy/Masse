# Masse — Dietcoke audio

Écrêteur à détail préservé, pensé pour pousser fort (club) sans que le kick et la basse effacent le reste.
Le son passe tout droit ; des « portes » (branches latérales, d'après le Gyraf G21) ne s'ouvrent que quand ça déborde et
retirent l'excès dans le grave (sous 500 Hz), en phase, pour laisser la place au détail sous le plafond. Ce qui dépasse encore
est écrêté, en ×4 (×2 dès 88,2 kHz) avec anti-repliement par primitive (ADAA).

![Interface](docs/interface.png)

**Drive** pousse dans l'écrêtage ; à 0 dB, un son sous 0 dBFS n'est pas écrêté, seul le Plafond fixe son niveau. **Doux → dur** règle la forme de l'écrêtage. **Détail** dose la place gardée pour ce qui est posé sur le kick
et la basse (0 : écrêteur classique). **Or** remonte les passages faibles, jusqu'à 6 dB, sans toucher aux crêtes.
**Plafond** fixe le niveau maximal ; *strict* interdit tout dépassement, à couper si un limiteur suit. *Lié à la sortie* baisse la sortie
d'autant que le Drive monte. *Volume égal* et *delta*
servent à l'écoute : à couper avant d'exporter.

Rien ne dépasse et Or à 0 : la sortie est identique à l'entrée. Latence : 560 échantillons à 48 kHz (11,7 ms), compensée par le DAW.

## Télécharger

Dernière version vérifiée (liens fixes) : [Masse Windows](https://github.com/V1ancy/Masse/releases/latest/download/Masse-Windows.zip), [Masse Mac](https://github.com/V1ancy/Masse/releases/latest/download/Masse-Mac.zip).

## Build

La version JSFX pour Reaper est dans `jsfx/Masse.jsfx` (même son, plus lourde).

Build local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests du moteur : `c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`

Police Outfit : SIL Open Font License 1.1 (`Resources/fonts/OFL.txt`).
