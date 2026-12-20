# Quellvergleich mit Carla und Cardinal

[Signal Cult für VCV Rack](https://rewired.github.io/signal-cult-vcv/) · [Aktualisierter Vergleich aller zehn Quelldateien](PROVENANCE.en.md)

Der folgende Bericht dokumentiert die frühere Prüfung von sechs Dateien.

Im geprüften Patchport-Quellstand fanden sich keine Hinweise auf übernommene
Implementierungen aus Carla oder Cardinal. Beide Projekte dienten als technische
Referenzen. Der Build benötigt weder Carla noch Cardinal als Bibliothek oder
Quellabhängigkeit.

## Prüfumfang

Alle sechs Patchport-Dateien unter `src/` wurden mit den C-, C++- und
Objective-C-Dateien in den folgenden Upstream-Snapshots verglichen. Der erste
Durchlauf suchte zusammenhängende Treffer ab 22 identischen Code-Tokens.
Der zweite Durchlauf suchte ab 44 Tokens und vereinheitlichte Bezeichner und
Zeichenketten, um auch umbenannte Passagen zu erkennen. Kommentare und
Whitespace waren im Tokenvergleich ausgeklammert. Die Treffer wurden im
jeweiligen Quellkontext geprüft.

- [Carla, Revision 97a9e07](https://github.com/falkTX/Carla/tree/97a9e0740baf6df2df942495c02532a624c44682),
  1.435 Dateien. Der exakte Vergleich ergab keine Treffer. Die beiden
  normalisierten Treffer betreffen dieselbe Zuweisung und Lambda-Struktur in
  der mitgelieferten Ableton-Link-Implementierung. Die umgebende Logik
  unterscheidet sich.
- [Cardinal, Revision 0a530b7](https://github.com/DISTRHO/Cardinal/tree/0a530b73273afc914ec71a78e9165cd28c53b599),
  260 Dateien. Die drei exakten Treffer sind die chromatische Notennamen-Tabelle
  in [HostMIDI-Gate](https://github.com/DISTRHO/Cardinal/blob/0a530b73273afc914ec71a78e9165cd28c53b599/plugins/Cardinal/src/HostMIDI-Gate.cpp#L502),
  aufeinanderfolgende NanoVG-Zeichenaufrufe in
  [Ildaeil](https://github.com/DISTRHO/Cardinal/blob/0a530b73273afc914ec71a78e9165cd28c53b599/plugins/Cardinal/src/Ildaeil.cpp#L2396)
  und ein Menü-Separator mit anschließendem Menüeintrag in
  [MenuBar](https://github.com/DISTRHO/Cardinal/blob/0a530b73273afc914ec71a78e9165cd28c53b599/src/override/MenuBar.cpp#L212).
  Die normalisierten Treffer bestehen überwiegend aus Include-Listen und
  Rack-Parametervorgaben. Der Vergleich mit den umgebenden Funktionen ergab
  keine übereinstimmenden Implementierungen.

Der Vergleich umfasst die Dateien in diesen beiden Git-Archiven. Ältere Revisionen,
separat ausgecheckte Submodule und stark umgeschriebene Passagen lassen sich
damit nicht beurteilen. Die in Patchport eingebundenen Komponenten und ihre
Lizenzhinweise stehen in [NOTICE.md](../NOTICE.md).
