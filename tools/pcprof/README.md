# pcprof — profil par fonction d'un programme Helios sous t4

`~/t4-temps/t4` lancé avec `T4PCPROF=préfixe` (et le temps simulé, `T4MHZ`) écrit toutes les 10 s simulées :
- `préfixe.N.pc` : les cycles passés dans chaque mot de code (N = numéro du nœud) ;
- `préfixe.N.mem` : une copie de la mémoire du nœud.

- `python3 -I pcprof.py binaire préfixe.N.pc préfixe.N.mem [nombre]` : cycles par fonction.
  Helios C met devant chaque fonction le mot `0x60f360f3` puis son nom : c'est la table des fonctions.
  L'adresse de chargement est retrouvée en cherchant le code du binaire dans la copie de la mémoire.
- `python3 -I pcannot.py binaire préfixe.N.pc préfixe.N.mem fonction` : la fonction désassemblée
  (`tdis.py` du dépôt [RetroTransputers/Parsytec-Transputers-Tools](https://github.com/RetroTransputers/Parsytec-Transputers-Tools), chemin dans `TDIS`,
  par défaut `~/Parsytec-Transputers-Tools/tools/tdis/tdis.py`), avec les cycles de chaque mot de 4 octets.

`tests/helios-opt.sh` fait le profil avec `PCPROF=préfixe`. Avec `T4PCPROFSNAP=1`, t4 écrit aussi `préfixe.N.k.pc` à chaque écriture (toutes les 10 s simulées) ; `pcprof.py ... nombre base.pc` ne compte que les cycles passés depuis l'instantané `base.pc`.
