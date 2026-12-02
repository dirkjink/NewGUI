Diese Dialoge, die aus dem Fenster herausgleiten, hießen **Sheets**. Sie stammen aus macOS (damals Mac OS X), nicht aus OS/2. Ich habe keinen Beleg gefunden, dass OS/2 so etwas hatte. Ich vermute, du hast die beiden Systeme verwechselt.

**Was ein Sheet ist**

Apple definiert ein Sheet als Dialog, der an ein bestimmtes Fenster gebunden ist. So verliert man nie den Überblick, zu welchem Fenster ein Dialog gehört. Beim Öffnen und Schließen schien es aus der Titelleiste herauszugleiten.

Ein Sheet ist **dokumentmodal**: Solange es offen ist, ist nur dieses Fenster blockiert. Ein anwendungsmodaler Dialog sperrt dagegen die ganze Anwendung. Mit anderen Dokumenten oder Programmen konnte man während eines offenen Sheets weiterarbeiten.

**Interessantes Detail für Entwickler**

Weil Sheets nur das eigene Fenster sperren, kehren die Cocoa-Aufrufe zum Anzeigen sofort zurück. Wann der Benutzer das Sheet schließt, meldet eine Callback-Methode. Es gibt also keine eigene Ereignisschleife wie bei klassischen modalen Dialogen (`WinProcessDlg` in OS/2, `DialogBox` in Windows): Das Programm wartet nicht, sondern läuft ereignisgesteuert weiter. Der Programmierstil ist dadurch ein anderer.

**Zeitliche Einordnung**

- **2000/2001:** Die Aqua-Oberfläche wurde auf der Macworld 2000 vorgestellt. In einem Produkt erschien sie zuerst im Juli 2000 mit iMovie 2, ein Jahr später mit Mac OS X 10.0. Ein Chromium-Entwickler schreibt, er habe beim Webcast zur Vorstellung der Public Beta sofort erkannt, wie genial Sheets waren.
- **2001:** Wie schnell das zur Erwartung wurde, zeigt ein Mozilla-Fehlerbericht von 2001. Der Melder beanstandete, dass er einen anwendungsmodalen Dialog bekam, und erwartete stattdessen ein fenstermodales Sheet aus der Titelleiste.
- **2009:** Chromium baute auf diesem Prinzip „tab-modale“ Sheets, die nur einen einzelnen Tab sperren.
- **Ab Big Sur (2020):** Laut Wikipedia graut macOS das Fenster aus und setzt den Dialog in die Mitte. Die Schlitz-Animation entfiel.

**Bezug zu OS/2**

Mit Parent und Owner konnte man in OS/2 einen Dialog technisch innerhalb eines Fensters anzeigen, wie in der vorigen Antwort beschrieben. Das war aber eine Folge des Fenstermodells, keine gestaltete Dialogform mit eigenem Aussehen, Animation und Programmiermodell. Sheets dürfen also nicht auf die Liste der OS/2-Ideen.

Ob es bei NeXTSTEP einen Vorläufer gab, habe ich nicht geprüft.