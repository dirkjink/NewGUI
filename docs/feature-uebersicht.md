# NewGUI – Was die Bibliothek kann

| | |
|---|---|
| **Stand** | 2026-11-30 (`main` nach PR #217) |
| **Quellen** | Quellcode (`include/ngui/`, `src/`, `examples/`), Projektdokumente, Beschreibungen der gemergten Pull-Requests #1–#217 |
| **Vertiefung** | [`canvas-core-profil-spezifikation.md`](canvas-core-profil-spezifikation.md), [`CONVENTIONS.md`](../CONVENTIONS.md), [API-Referenz](https://dirkjink.github.io/NewGUI/api/) |

## Zu diesem Dokument

Dieses Dokument erklärt, was NewGUI ist und was es kann. Es richtet sich an Leser, die NewGUI und sein Vorbild Haiku nicht kennen: an Entwickler, die prüfen wollen, ob die Bibliothek für sie in Frage kommt, an Mitwirkende, die sich einarbeiten, und an Interessierte ohne tiefe Kenntnisse von Benutzeroberflächen. Grundkenntnisse im Programmieren helfen, die Code-Beispiele sind in C++.

Jedes Kapitel beginnt mit der Frage, worum es geht und warum das wichtig ist. Danach folgt, wie NewGUI die Aufgabe löst, oft mit einem kurzen Beispiel. Fachbegriffe werden beim ersten Auftreten erklärt und stehen zusätzlich im [Glossar](#glossar) am Ende. Am Ende jedes Kapitels steht in kleiner Schrift, in welchen Pull-Requests die Funktionen entstanden sind. Wer tiefer einsteigen will, findet dort die ausführliche Beschreibung.

---

## Inhalt

1. [Was ist NewGUI?](#1-was-ist-newgui)
2. [Die Grundidee: wie eine Anwendung aufgebaut ist](#2-die-grundidee-wie-eine-anwendung-aufgebaut-ist)
3. [Wie gezeichnet wird](#3-wie-gezeichnet-wird)
4. [Fenster](#4-fenster)
5. [Views: die Bausteine im Fenster](#5-views-die-bausteine-im-fenster)
6. [Layout: Anordnen ohne feste Koordinaten](#6-layout-anordnen-ohne-feste-koordinaten)
7. [Controls](#7-controls)
8. [Menüs](#8-menüs)
9. [Listen und Tabellen](#9-listen-und-tabellen)
10. [Text](#10-text)
11. [Das Aussehen: Looks und Fensterrahmen](#11-das-aussehen-looks-und-fensterrahmen)
12. [Farben, Hell und Dunkel](#12-farben-hell-und-dunkel)
13. [Bilder, Icons, Dateitypen und Mauszeiger](#13-bilder-icons-dateitypen-und-mauszeiger)
14. [Betriebssysteme: die Plattformschicht](#14-betriebssysteme-die-plattformschicht)
15. [Daten austauschen: Zwischenablage und Drag & Drop](#15-daten-austauschen-zwischenablage-und-drag--drop)
16. [Benachrichtigungen](#16-benachrichtigungen)
17. [Barrierefreiheit](#17-barrierefreiheit)
18. [Mehrsprachigkeit](#18-mehrsprachigkeit)
19. [Exportieren, Screenshots und Drucken](#19-exportieren-screenshots-und-drucken)
20. [Automatisieren: Scripting, Fernsteuerung, Aufzeichnung](#20-automatisieren-scripting-fernsteuerung-aufzeichnung)
21. [Anwendungen testen](#21-anwendungen-testen)
22. [Leistung](#22-leistung)
23. [Wie das Projekt Qualität und Sicherheit prüft](#23-wie-das-projekt-qualität-und-sicherheit-prüft)
24. [Bauen, Abhängigkeiten und Einstellungen](#24-bauen-abhängigkeiten-und-einstellungen)
25. [Grenzen und bewusste Entscheidungen](#25-grenzen-und-bewusste-entscheidungen)
- [Glossar](#glossar)

---

## 1. Was ist NewGUI?

### 1.1 Ein UI-Toolkit

Fast jedes Programm mit grafischer Oberfläche braucht dieselben Dinge: Fenster, Buttons, Eingabefelder, Listen und Menüs. Es muss Text in vielen Sprachen darstellen, auf Maus und Tastatur reagieren und auf verschiedenen Bildschirmen scharf aussehen. Diese Arbeit schreibt niemand für jedes Programm neu. Dafür gibt es **UI-Toolkits**: Bibliotheken, die die Bausteine einer Oberfläche fertig mitbringen. Bekannte Beispiele sind Qt, GTK und wxWidgets.

NewGUI ist ein solches Toolkit. Es ist in C++23 geschrieben, steht unter der freien MIT-Lizenz und läuft unter Linux, Windows und macOS.

### 1.2 Das Vorbild: BeOS und Haiku

In den 1990er-Jahren entwickelte die Firma Be Inc. das Betriebssystem **BeOS**. Es war für seine flüssige, nie stockende Oberfläche bekannt. Der Grund lag in seiner Bauweise: Jedes Fenster lief in einem eigenen Thread, und die Teile eines Programms redeten über Nachrichten miteinander, statt sich gegenseitig direkt zu verändern. Seit 2001 entwickelt eine Gemeinschaft das freie Betriebssystem **Haiku** als Nachfolger von BeOS. Der Teil von Haiku, der Fenster und Controls bereitstellt, heißt **Interface Kit**.

NewGUI übernimmt dieses Interface Kit und bringt es auf die verbreiteten Betriebssysteme. Wer Haiku kennt, findet die vertrauten Klassen wieder: `BApplication`, `BWindow`, `BView`, `BButton`, `BMessage`. Das „B“ am Anfang stammt aus BeOS. Wer Haiku nicht kennt, bekommt ein durchdachtes, über Jahrzehnte erprobtes Modell für Oberflächen.

Große Teile des Codes sind direkt aus Haiku übertragen, Zeile für Zeile, wo das möglich war. Das gilt etwa für die Layout-Engine, die Controls und das Aussehen der Oberfläche. So lassen sich Fehlerbehebungen aus Haiku übernehmen, und das Verhalten ist bekannt und erprobt. Haikus Code steht wie NewGUI unter der MIT-Lizenz.

### 1.3 Was NewGUI anders macht als das Vorbild

NewGUI übernimmt Haikus Ideen, aber nicht alle seine Eigenheiten:

- **Modernes C++:** Wem ein Objekt gehört, steht in der Signatur einer Funktion. Fehler kommen als Rückgabewert statt als Zahlencode, und es werden Typen der Standardbibliothek verwendet. Abschnitt 2.5 erklärt das.
- **Eigene Canvas-Schicht:** Haiku zeichnet über einen zentralen Dienst des Betriebssystems, den app_server. Den gibt es unter Linux, Windows und macOS nicht. NewGUI zeichnet deshalb über eine eigene Schicht und lässt die Pixel von der Grafikbibliothek **Skia** erzeugen, die auch Chrome und Android verwenden (Kapitel 3).
- **Neue Fähigkeiten**, die Haiku nicht hat: das Aussehen zur Laufzeit wechseln, rechts-nach-links geschriebener Text, Unterstützung für Screenreader, Export als PDF und SVG, ein Test-Kit für Anwendungen und einiges mehr. Kapitel 25 fasst zusammen, wo NewGUI über Haiku hinausgeht und wo es bewusst weniger kann.

### 1.4 Stand des Projekts

NewGUI ist in der **Port-Phase**: Code aus Haiku wird übertragen und an die neue Umgebung angepasst. Die API ist noch nicht stabil und kann sich bis zur ersten öffentlichen Version ändern. Ab Version 1.0 soll Semantic Versioning gelten: Eine inkompatible Änderung erhöht dann die Hauptversionsnummer.

### 1.5 Ein erstes Beispiel

Ein vollständiges Programm mit einem Fenster, einer Beschriftung und einem Button sieht in NewGUI ungefähr so aus. Es ist eine gekürzte Form der mitgelieferten Demo.

```cpp
// Eine Nachricht, die der Button beim Klicken schickt
constexpr std::uint32_t kClicked = FourCharCode("clck");

class CounterWindow : public BWindow {
public:
    CounterWindow()
        : BWindow(gfx::Rect{100, 100, 400, 250}, "Zähler", BWindowLook::Titled,
                  BWindowFlag::QuitOnWindowClose | BWindowFlag::AutoUpdateSizeLimits)
    {
        auto label = std::make_unique<BStringView>("label", "Noch nicht geklickt");
        fLabel = label.get();
        auto button = std::make_unique<BButton>("Klick mich",
                                                std::make_unique<BMessage>(kClicked));

        // Anordnung: untereinander, mit dem Fensterrand, den das Aussehen vorgibt
        BLayoutBuilder::Group<>(this, BOrientation::Vertical)
            .SetInsets(kUseWindowInsets)
            .Add(std::move(label))
            .Add(std::move(button))
            .End();
    }

    void MessageReceived(BMessage* message) override
    {
        if (message->what == kClicked) {
            fLabel->SetText("Geklickt: " + std::to_string(++fCount));
            return;
        }
        BWindow::MessageReceived(message);
    }

private:
    BStringView* fLabel = nullptr;
    int fCount = 0;
};

class CounterApp : public BApplication {
public:
    CounterApp(int argc, char** argv)
        : BApplication("application/x-vnd.example-counter", argc, argv) {}

    void ReadyToRun() override
    {
        auto window = std::make_unique<CounterWindow>();
        window->Show();
        (void)BLooper::Run(std::move(window));   // das Fenster läuft ab jetzt in seinem Thread
    }
};

int main(int argc, char** argv)
{
    // Einmalige Einrichtung: Backend, Schriften, Plattform
    gfx::SkiaBackend::Register(gfx::BackendRegistry::Default());
    auto fonts = text::FontTextSystem::Create(text::SystemFontSource());
    TextSystem::SetDefault(fonts->get());
    (void)platform::SdlPlatform::Register(platform::PlatformRegistry::Default());

    CounterApp app(argc, argv);
    (void)app.UsePlatform(std::string_view());
    return app.Run();                            // blockiert, bis die Anwendung endet
}
```

Schon dieses kleine Beispiel zeigt die wichtigsten Ideen, die das nächste Kapitel erklärt. Der Button ruft keine Funktion auf, er schickt eine **Nachricht**. Das Fenster bekommt sie in `MessageReceived()` und reagiert darauf. Wo Beschriftung und Button stehen, rechnet ein **Layout** aus, nicht der Programmierer. Und das Fenster läuft mit `BLooper::Run()` in einem **eigenen Thread**.

---

## 2. Die Grundidee: wie eine Anwendung aufgebaut ist

### 2.1 Anwendung, Fenster, Views

Eine NewGUI-Anwendung besteht aus drei Ebenen:

- Die **Anwendung** (`BApplication`) gibt es genau einmal pro Programm. Sie läuft im Main-Thread des Programms, kennt alle Fenster und entscheidet, wann das Programm endet.
- **Fenster** (`BWindow`) sind die Rechtecke auf dem Bildschirm, die der Benutzer verschieben, vergrößern und schließen kann.
- **Views** (`BView`) sind die Bausteine im Fenster: ein Button, ein Textfeld, eine Liste, aber auch unsichtbare Behälter, die andere Views gruppieren. Views bilden einen Baum: Ein Fenster hat eine Wurzel-View, die hat Kinder, die wieder Kinder haben können. Ein Einstellungsdialog ist zum Beispiel ein Fenster mit einem Rahmen „Optionen“, darin zwei Checkboxen, darunter zwei Buttons.

Der Baum bleibt bestehen, solange das Fenster lebt. Ein Button ist ein dauerhaftes Objekt, das sich seinen Zustand merkt und sich selbst neu zeichnet, wenn sich etwas ändert. Man nennt das einen **retained mode**, im Gegensatz zu Toolkits, bei denen das Programm in jedem Bild die ganze Oberfläche neu beschreibt.

### 2.2 Jedes Fenster hat seinen eigenen Thread

Ein **Thread** ist ein Teil eines Programms, der unabhängig von den anderen abläuft. Mehrere Threads laufen gleichzeitig, auf Rechnern mit mehreren Prozessorkernen auch wirklich parallel.

In vielen Toolkits laufen alle Fenster in einem einzigen Thread. Rechnet ein Fenster lange, etwa beim Laden einer großen Datei, steht die ganze Oberfläche still. In NewGUI hat wie bei Haiku jedes Fenster seinen eigenen Thread. Ein beschäftigtes Fenster hält die anderen nicht auf.

Dafür gilt eine strenge Regel: **Kein Thread fasst die Views eines anderen Fensters an.** Wer etwas von einem anderen Fenster will, schickt ihm eine Nachricht. Das Fenster bearbeitet sie, wenn es an der Reihe ist, in seinem eigenen Thread. So gibt es keine gleichzeitigen Zugriffe auf dieselben Daten und keine schwer zu findenden Fehler, die nur manchmal auftreten.

Ein Objekt, das in einem eigenen Thread Nachrichten nacheinander abarbeitet, heißt **Looper** (`BLooper`). Fenster und Anwendung sind Looper. Für eigene Hintergrundaufgaben kann ein Programm weitere Looper anlegen.

NewGUI macht den Besitz ausdrücklich: `BLooper::Run(std::move(window))` übergibt das Fenster an seinen Thread und liefert eine Adresse (`BMessenger`) zurück, über die andere es erreichen. Endet die Schleife, räumt der Thread das Fenster selbst ab. Haiku erlaubte, einen fremden Looper von außen zu sperren und direkt zu verändern; das gibt es in NewGUI nicht.

### 2.3 Nachrichten

Eine **Nachricht** (`BMessage`) ist wie ein Umschlag mit einem Code und beliebig vielen beschrifteten Feldern. Der Code (`what`) sagt, worum es geht, die Felder tragen die Daten:

```cpp
BMessage message(kSaveDocument);
message.AddString("path", "/home/anna/brief.txt");
message.AddInt32("encoding", 1);
```

Ein Feld kann Text, Zahlen, Wahrheitswerte, Punkte, Rechtecke, Farben, Rohdaten oder andere Nachrichten enthalten, und mehrere Werte unter demselben Namen. Nachrichten lassen sich in Bytes umwandeln und zurück (`Flatten()`/`Unflatten()`). Deshalb können sie auch zwischen Programmen reisen (Kapitel 20) oder in Dateien gespeichert werden (Abschnitt 20.4).

Die Adresse eines Loopers ist ein **Messenger** (`BMessenger`). Über ihn schickt man Nachrichten auf zwei Arten:

- **asynchron**: abschicken und weiterarbeiten (`window.SendMessage(kRefresh)`);
- **synchron**: abschicken und auf die Antwort warten, höchstens bis zu einer Frist (`window.SendMessage(request, &reply, 1s)`).

Innerhalb eines Loopers kommen Nachrichten bei einem **Handler** (`BHandler`) an, meist einer View oder dem Fenster selbst. Er bearbeitet sie in `MessageReceived()`. **Filter** (`BMessageFilter`) können Nachrichten vorher prüfen, ändern oder verwerfen. Ein **Message-Runner** (`BMessageRunner`) schickt eine Nachricht in festen Abständen, etwa für einen Timer.

Auch Controls arbeiten so: Ein Button bekommt beim Erzeugen eine Nachricht und schickt beim Klicken eine Kopie davon ab, mit dem Absender und dem neuen Wert als zusätzlichen Feldern. Das Programm muss keine Callbacks anmelden. Es reagiert an einer Stelle, in `MessageReceived()`, auf alle Ereignisse eines Fensters.

### 2.4 Zeit, die sich steuern lässt

Vieles in einer Oberfläche hängt von der Zeit ab: Der Text-Cursor blinkt, ein Tooltip erscheint nach einer halben Sekunde, eine gedrückt gehaltene Taste wiederholt sich. In NewGUI fragt all das die **Clock** des Toolkits, nie direkt die Uhr des Betriebssystems. Im normalen Betrieb läuft die Clock in Echtzeit. In Tests steht sie still, bis der Test sie weiterstellt. So lassen sich auch zeitabhängige Abläufe exakt und wiederholbar prüfen, ohne dass ein Test eine Sekunde lang warten muss (Kapitel 21).

### 2.5 Fehler und Besitz

Zwei Regeln ziehen sich durch die ganze API und machen sie sicherer als das Vorbild:

- **Fehler sind Rückgabewerte.** Eine Funktion, die fehlschlagen kann, liefert `std::expected<Ergebnis, Error>`: entweder das Ergebnis oder eine Fehlerbeschreibung. Der Compiler erinnert daran, sie auszuwerten. Exceptions werfen die Funktionen von NewGUI nicht.
- **Besitz ist sichtbar.** Übergibt eine Funktion ein Objekt in fremden Besitz, nimmt sie einen `std::unique_ptr`. `AddChild(std::make_unique<BButton>(…))` heißt also: Die Eltern-View besitzt den Button ab jetzt und räumt ihn auf. `RemoveChild()` gibt ihn zurück. Wer welches Objekt freigeben muss, ist damit immer klar.

Haikus eigene Typen für Zeichenketten und Listen ersetzt NewGUI durch die der C++-Standardbibliothek (`std::string`, `std::vector`, `std::function`). Geometrie und Farben kommen aus dem eigenen Namensraum `ngui::gfx`. Dabei gibt es einen wichtigen Unterschied zu Haiku: Rechtecke sind **halboffen**. `Rect{0, 0, 10, 10}` ist genau 10 × 10 Pixel groß. Bei Haikus `BRect` gehört der rechte und untere Rand mit dazu, `BRect(0, 0, 9, 9)` ist dort 10 × 10 Pixel. Die halboffene Form vermeidet die typischen „um eins daneben“-Fehler.

### 2.6 Beispiel: der Weg eines Button-Klicks

Wie die Teile aus diesem Kapitel zusammenspielen, zeigt am besten ein einfacher Klick auf einen Button. Er durchläuft fünf Stationen und wechselt dabei einmal den Thread.

**1. Vom Betriebssystem zum Fenster.** Das Betriebssystem meldet den Mausklick über SDL an den Main-Thread des Programms (Kapitel 14). Die Plattformschicht macht daraus eine Nachricht `kMouseDown` und beim Loslassen eine Nachricht `kMouseUp`, jeweils mit Position, gedrückten Tasten und Zeitpunkt. Diese Nachrichten gehen an den Looper des Fensters. Ab hier läuft alles im **Thread des Fensters**; der Main-Thread kann sofort das nächste Ereignis annehmen.

**2. Welche View den Klick bekommt.** Das Fenster sucht die View unter dem Mauszeiger und ruft deren `MouseDown()` auf, mit der Position in den Koordinaten dieser View. Hat eine View die Maus gerade „gefangen“, bekommt sie die Ereignisse, auch wenn der Zeiger sie verlassen hat. Views mit einer Event-Maske (Abschnitt 5.2) hören zusätzlich mit.

**3. Drücken, verfolgen, loslassen.** Der Button reagiert in drei Schritten:

- `MouseDown()`: Er setzt seinen Wert auf „an“, damit er gedrückt gezeichnet wird, und fängt die Maus für die Dauer des Drückens.
- `MouseMoved()`: Verlässt der Zeiger den Button, springt er optisch zurück; kehrt der Zeiger zurück, ist er wieder gedrückt.
- `MouseUp()`: Nur wenn die Maustaste **über dem Button** losgelassen wird, löst er aus. Wer neben dem Button loslässt, bricht den Klick ab, wie man es von Oberflächen gewohnt ist.

**4. Die Nachricht wird verschickt.** Auslösen heißt `Invoke()`. Der Button nimmt die Nachricht, die er beim Erzeugen bekommen hat, macht eine Kopie und ergänzt drei Felder:

| Feld | Inhalt |
|---|---|
| `"when"` | der Zeitpunkt des Auslösens, von der Clock des Toolkits (Abschnitt 2.4) |
| `"source"` | ein Zeiger auf den Button, der ausgelöst hat |
| `"be:value"` | sein Wert, bei einem Umschalt-Button etwa an oder aus |

Die Kopie geht über einen Messenger an das Ziel des Buttons. Das geschieht **asynchron**: `Invoke()` kehrt sofort zurück und wartet nicht auf die Reaktion. Ein normaler Button springt danach wieder auf „aus“.

**5. Das Ziel reagiert.** Ohne eigene Angabe ist das Ziel das **Fenster**, in dem der Button liegt. Mit `SetTarget()` lässt sich ein anderes wählen: eine andere View, ein anderes Fenster, die Anwendung oder ein eigener Looper für Arbeit im Hintergrund. Liegt das Ziel in einem anderen Fenster, wechselt die Nachricht dabei den Thread. Der Looper des Ziels nimmt die Nachricht aus seiner Warteschlange und übergibt sie an `MessageReceived()`, wo das Programm reagiert:

```cpp
void MyWindow::MessageReceived(BMessage* message)
{
    if (message->what == kSave) {
        // message->GetInt32("be:value", 0), message->GetInt64("when", 0) …
        return;
    }
    BWindow::MessageReceived(message);
}
```

**Andere Wege zum selben Ziel.** Ein Klick ist nicht die einzige Art, einen Button auszulösen. Alle folgenden Wege münden in dasselbe `Invoke()` und erzeugen dieselbe Nachricht:

- Hat der Button den Fokus, lösen **Enter** und die **Leertaste** ihn aus (Abschnitt 5.3).
- **Enter** im Fenster löst den Default-Button aus (Abschnitt 7.1).
- Ein **Screenreader** löst ihn über die Aktion „click“ aus (Kapitel 17).
- Im **Test** schickt `Driver::Click()` echte Maus-Nachrichten und durchläuft den ganzen Weg ab Station 2 (Kapitel 21).

**Was dieses Modell bringt.**

- **Lose Kopplung:** Der Button kennt keine Funktion des Programms, nur eine Nachricht und eine Adresse. Beides lässt sich jederzeit austauschen (`SetMessage()`, `SetTarget()`).
- **Keine Blockade:** Der Button wartet nicht auf die Verarbeitung. Dauert sie lange und liegt das Ziel in einem eigenen Looper, bleibt das Fenster bedienbar.
- **Eine zentrale Stelle:** Alle Controls eines Fensters landen standardmäßig in einem einzigen `MessageReceived()` und werden am Code der Nachricht (`what`) unterschieden.
- **Prüfbarkeit:** Weil alles über Nachrichten läuft, kann ein Test dieselben Nachrichten erzeugen wie ein Benutzer und die Reaktion an derselben Stelle beobachten.

<sub>Entstanden in PRs #10, #27–#31, #35, #36.</sub>

---

## 3. Wie gezeichnet wird

### 3.1 Vom Aufruf zum Pixel

Wenn ein Button sich zeichnet, entstehen nicht sofort Pixel. Der Weg hat vier Stationen:

1. **Aufzeichnen:** Die View zeichnet auf eine **Canvas**: „fülle dieses Rechteck mit Grau, zeichne diese Linie, schreibe diesen Text“. Die Canvas führt diese Befehle nicht aus, sie schreibt sie nur auf.
2. **DisplayList:** Das Ergebnis ist eine **DisplayList**, eine unveränderliche Liste von Zeichenbefehlen, vergleichbar mit einem Rezept. Die Listen der Kinder werden in die der Eltern eingebettet; am Ende hat das Fenster eine Liste für seinen ganzen Inhalt.
3. **Rastern:** Ein **Backend** (eine Grafikbibliothek wie Skia) führt das Rezept aus und berechnet die Pixel. Dieser Schritt heißt Rastern.
4. **Anzeigen:** Die fertigen Pixel kommen in das Fenster auf dem Bildschirm.

### 3.2 Warum aufzeichnen statt direkt zeichnen?

Der Umweg über die Liste hat mehrere Vorteile:

- **Austauschbarer Renderer:** Oberhalb der Liste weiß niemand, welche Grafikbibliothek am Ende die Pixel macht. NewGUI kann mit Skia oder mit Blend2D zeichnen, ohne dass sich an Views oder Controls etwas ändert. Keine einzige Zeile außerhalb des Backends sieht einen Typ von Skia.
- **Dieselbe Zeichnung, viele Ziele:** Eine Liste lässt sich auf den Bildschirm bringen, aber auch als SVG- oder PDF-Datei speichern, ausdrucken oder als Bild in einen Test geben (Kapitel 19 und 21).
- **Grafikkarte:** Manche Systeme erlauben das Zeichnen über die Grafikkarte nur im Main-Thread. Die Fenster zeichnen ihre Listen deshalb in ihren eigenen Threads auf, und der Main-Thread rastert sie auf der Grafikkarte (Abschnitt 3.4).
- **Prüfbarkeit:** Eine Liste lässt sich als Text ausgeben und vergleichen, ganz ohne Pixel.

### 3.3 Was die Canvas kann

Die Canvas bietet einen bewusst kleinen Satz von Befehlen, das **Core-Profil**. Er reicht für alle Controls und Looks von Haiku:

- Rechtecke, Rechtecke mit runden Ecken, Ringe, Ellipsen, konvexe Vielecke füllen;
- Rechtecke, Linienzüge und Bögen umranden, Linien ziehen;
- Bilder zeichnen und Text in Form von vorbereiteten Glyphen (siehe Kapitel 10);
- Farben oder **lineare Farbverläufe** mit zwei bis vier Farben;
- einen Ausschnitt festlegen, außerhalb dessen nichts gezeichnet wird (**Clipping**), und den Ursprung verschieben.

Für besondere Fälle gibt es ein **Extended-Profil**: beliebige Pfade aus Linien und Bézier-Kurven (für `BShape`), um 90° gedrehter Text (für seitliche Tabs) und künstlich fett gezeichneter Text (False Bold).

Eine Regel sorgt dafür, dass die Oberfläche scharf bleibt. Waagerechte und senkrechte Kanten werden genau auf Pixelgrenzen gelegt und **ohne Antialiasing** gezeichnet. **Antialiasing** mischt an schrägen Kanten Zwischentöne ein, damit sie nicht treppig aussehen. Bei geraden Kanten würde sie dagegen die 1 Pixel breiten Linien, aus denen Haikus Buttons und Rahmen bestehen, unscharf machen. Alles Runde und Schräge wird geglättet.

### 3.4 Die Renderer

| Renderer | Wofür |
|---|---|
| **Skia** | Der Standard. Skia zeichnet auf dem Prozessor (CPU) oder über OpenGL auf der Grafikkarte (GPU). |
| **Blend2D** | Ein zweiter, unabhängiger Renderer, nur auf der CPU. Er beweist, dass die Canvas-Schicht wirklich austauschbar ist. `NGUI_BACKEND=blend2d` startet jede Anwendung damit. Was er anders macht als Skia, steht in Abschnitt 3.5. |
| **Dump** | Gibt eine Liste als lesbaren Text oder JSON aus, für Tests und Fehlersuche. |
| **Export** | Schreibt Listen als SVG oder PDF (Kapitel 19). |

Die Grafikkarte nutzt NewGUI auf Wunsch (`NGUI_RENDERER=gpu`), mit Skia als Renderer. Gibt es kein OpenGL, wird auf dem Prozessor gezeichnet.

### 3.5 Skia und Blend2D im Vergleich

Für das Zeichnen der Oberfläche sind die beiden Renderer austauschbar, ohne dass ein Programm etwas ändern muss: `NGUI_BACKEND=blend2d` genügt. Ohne Funktionsverlust ist der Tausch aber nicht. Einige Fähigkeiten gibt es nur mit Skia, und das Ergebnis ist nicht in jedem Pixel gleich.

**Was gleich funktioniert.** Beide setzen das ganze Core-Profil der Canvas um und dazu die Teile des Extended-Profils, die NewGUI nutzt: Bézier-Pfade und konkave Vielecke für `BShape` und `BPolygon`, gedrehten Text und False Bold. Alle drei Looks, Text aus denselben Schriftdateien, Icons, Fensterrahmen, PNG-Dateien für Screenshots und das Rastern nur der geänderten Bereiche (Abschnitt 3.6) funktionieren mit beiden. Gerade Kanten, also Rechtecke, Rahmen und waagerechte oder senkrechte Linien, zeichnen beide bei den Skalierungen 1, 1,5 und 2 **Pixel für Pixel gleich**. Ein Test prüft das für jeden Zeichenaufruf des BeOS- und des Haiku-Looks in jedem Zustand.

**Was nur mit Skia geht.** Ein Renderer meldet, was er kann (`Capabilities()`). Fehlt einem Renderer eine Fähigkeit, fällt NewGUI still auf das zurück, was er kann:

| Fähigkeit | mit Blend2D |
|---|---|
| Zeichnen auf der GPU (`NGUI_RENDERER=gpu`) | nicht möglich; es wird auf der CPU gezeichnet |
| Lineares Blending (`NGUI_BLENDING=linear`, Abschnitt 3.8) | ohne Wirkung; Blend2D mischt immer in den gespeicherten Werten. Icons blenden trotzdem linear, weil lunasvg das unabhängig vom Renderer tut |
| Antialiasing abschalten (`Paint::antialias = false`) | wird nicht beachtet; Blend2D glättet runde und schräge Formen immer. Gerade Kanten betrifft das nicht, sie sind ohnehin ungeglättet |
| PDF-Export und Drucken (Kapitel 19) | bleiben möglich, brauchen aber die Skia-Bibliothek: `ExportPdf()`, `PdfDocument` und der Druckdienst gehören zu `ngui_skia` und rendern immer mit Skia, auch wenn die Fenster mit Blend2D zeichnen. Ein Programm ganz ohne Skia kann weder PDF erzeugen noch drucken |

**Kleine sichtbare Unterschiede.** Zwei verschiedene Rasterer decken die Pixel an geglätteten Kanten nicht genau gleich ab:

- Runde und schräge Formen (Pfeile, Häkchen, Radio-Buttons, die Verläufe des Haiku-Looks) und Text sehen gleich aus, sind aber nicht pixelgleich. Gemessen weicht ein Pixel im Mittel um höchstens 2 von 255 Helligkeitsstufen ab; stärkere Abweichungen betreffen höchstens 10 von 4000 Pixeln.
- Skia legt Glyphen auf eine von vier Zwischenpositionen je Pixel und Achse, Blend2D an die genaue Position.
- Blend2D rechnet Farbverläufe intern mit vormultipliziertem Alpha. Damit Verläufe zwischen Farben unterschiedlicher Deckkraft trotzdem wie bei Skia aussehen, unterteilt das Backend sie in 16 Schritte.
- Bild-Snapshots (Kapitel 21) haben deshalb je Renderer eigene Referenzbilder.

**Leistung.** Blend2D kennt als Clip nur ein einzelnes Rechteck. Besteht der Clip aus mehreren Rechtecken, etwa weil ein überlappendes Fenster eine Lücke hineinschneidet, zeichnet Blend2D jede Operation einmal je Rechteck. Skia beschneidet dagegen in einem Durchgang. Gemessen an einem Bereich mit 448 Zeichenoperationen auf 512 × 512 Pixeln:

| Rechtecke im Clip | Skia | Blend2D |
|---:|---:|---:|
| 1 | 1,82 ms | 0,58 ms |
| 16 | 1,78 ms | 3,32 ms |
| 256 | 2,21 ms | 48,3 ms |

Bei einfachen Clips ist Blend2D also schneller, ab etwa zehn Rechtecken langsamer. In echten Fenstern ist fast jeder Clip ein einzelnes Rechteck: Im Fenster der Leistungsmessungen galt das für 1848 von 1849 Operationen.

**Fazit.** Blend2D ist ein vollwertiger Ersatz, um die Oberfläche auf der CPU zu zeichnen, und der Beweis, dass die Canvas-Schicht wirklich austauschbar ist. GPU, lineares Blending und abschaltbares Antialiasing gibt es aber nur mit Skia, und PDF und Drucken brauchen Skia als Bibliothek. Skia bleibt deshalb der Standard.

### 3.6 Nur neu zeichnen, was sich geändert hat

Ein Fenster zeichnet nicht bei jeder Änderung seinen ganzen Inhalt neu. Ändert sich etwas, etwa die Beschriftung eines Buttons oder der Wert eines Sliders, ruft die View `Invalidate()` auf. Damit erklärt sie sich für **ungültig** (invalid): Ihr Inhalt stimmt nicht mehr und muss neu gezeichnet werden. Das passiert nicht sofort, sondern im nächsten Frame-Zyklus des Fensters (Abschnitt 4.1). Gespart wird dabei auf drei Stufen:

1. **Sammeln:** Das Fenster merkt sich das Rechteck jeder ungültigen View als **Dirty-Rechteck**. Ruft ein Programm `Invalidate()` mehrmals hintereinander auf, entsteht trotzdem nur ein einziger Frame. Ein Rechteck, das in einem schon notierten liegt, kommt nicht dazu; ein größeres ersetzt die kleineren, die es überdeckt.
2. **Aufzeichnen:** Nur die ungültigen Views rufen ihr `Draw()` erneut auf und zeichnen eine neue DisplayList auf. Alle anderen Views behalten ihre DisplayList aus dem vorigen Frame. Beim Zusammensetzen der Liste des Fensters werden davon nur Verweise kopiert, nicht die Zeichenbefehle selbst.
3. **Rastern und Anzeigen:** Auf der CPU rastert das Backend nur die Dirty-Rechtecke neu (`BeginPartialFrame()`). Die Surface behält alle übrigen Pixel aus dem vorigen Frame. Auch an das Fenster auf dem Bildschirm gehen nur diese Bereiche.

Blinkt zum Beispiel der Text-Cursor in einem großen Fenster, wird nur das schmale Rechteck um ihn neu berechnet und übertragen, nicht das ganze Fenster. Wie viel das ausmacht, zeigen die Messungen in Kapitel 22.

Zwei Einschränkungen gelten:

- Der kleinste ungültige Bereich ist eine ganze View. Haikus `Invalidate(rect)` für einen Ausschnitt einer View gibt es nicht, weil die DisplayList einer View nur als Ganzes neu aufgezeichnet wird. Wer große Views hat, die sich nur stellenweise ändern, teilt sie besser in mehrere kleinere Views auf.
- Auf der GPU rendert der Main-Thread die ganze Liste des Fensters in jedem Frame neu. Für die Grafikkarte ist das billig. Das Aufzeichnen beschränkt sich aber auch dort auf die ungültigen Views.

Ein ganzes Fenster wird nur neu gezeichnet, wenn es sich als Ganzes ändert: beim ersten Anzeigen, nach einer Größenänderung, beim Wechsel des Looks, der Farben oder der Art des Farbmischens (Abschnitt 3.8) und wenn sich der Rahmen ändert, den NewGUI selbst zeichnet.

### 3.7 Scharfe Darstellung auf hochauflösenden Bildschirmen

Moderne Bildschirme haben oft doppelt so viele Pixel pro Zentimeter wie früher. Damit die Oberfläche dort nicht winzig erscheint, rechnet NewGUI in **logischen Pixeln** und multipliziert erst beim Rastern mit dem Faktor des Bildschirms (1, 1,5, 2 …). Dieselbe DisplayList ergibt auf einem normalen Bildschirm ein scharfes Bild und auf einem hochauflösenden ein doppelt so detailliertes.

### 3.8 Farben mischen

Wo etwas halbtransparent gezeichnet wird, etwa ein Schatten, müssen zwei Farben gemischt werden. Bildschirmfarben sind nicht linear gespeichert: Der Zahlenwert 128 ist für das Auge nicht halb so hell wie 255. Mischt man einfach die gespeicherten Zahlen (**gammanaiv**), werden Übergänge etwas zu dunkel. Mischt man im physikalisch richtigen, linearen Licht, sieht es natürlicher aus. Haiku mischt die Oberfläche gammanaiv, seine Icons aber linear. NewGUI macht es genauso und erlaubt zusätzlich, mit Skia die ganze Oberfläche linear zu mischen (Kapitel 12).

<sub>Entstanden in PRs #10–#16, #19, #20, #79, #100, #101, #119, #120, #155, #159, #177, #193.</sub>

---

## 4. Fenster

### 4.1 Was ein Fenster tut

Ein Fenster (`BWindow`) ist ein Looper mit einem eigenen Thread und einem Baum von Views. Es nimmt die Eingaben des Benutzers vom Betriebssystem entgegen und leitet sie an die richtige View weiter: Mausklicks an die View unter dem Zeiger, Tastendrücke an die View mit dem **Fokus**, also an das gerade aktive Eingabefeld.

Ändert sich etwas, durchläuft das Fenster einen **Frame-Zyklus**: Es sammelt die Bereiche, die neu gezeichnet werden müssen, berechnet bei Bedarf das Layout neu, lässt die betroffenen Views zeichnen, setzt die DisplayList zusammen und bringt das Ergebnis auf den Bildschirm.

### 4.2 Fensterarten

Nicht jedes Fenster ist ein gewöhnliches Dokumentfenster. Wie bei Haiku beschreiben zwei Eigenschaften, was für ein Fenster es ist.

Der **Window-Look** (`BWindowLook`) bestimmt die äußere Erscheinung:

| Look | Erscheinung |
|---|---|
| `Titled` | normales Fenster mit Titelleiste |
| `Document` | wie `Titled`, mit dem Resize-Knob in der Ecke, wo sich die Scrollbars treffen |
| `Modal` | Rahmen ohne Titelleiste, für Dialoge |
| `Floating` | schmalerer Rahmen und kleinere Titelleiste, für Werkzeugpaletten |
| `Bordered` | nur ein Rahmen |
| `NoBorder` | ganz ohne Rahmen |

Das **Window-Feel** (`BWindowFeel`) bestimmt das Verhalten gegenüber anderen Fenstern:

- **Normal:** ein gewöhnliches Fenster.
- **Modal:** Solange ein modales Fenster offen ist, nehmen andere Fenster keine Eingaben an, auch nicht ihre Popups (Menüs, Farbwähler). Ein Klick auf sie holt den Dialog nach vorn. Ein modales Fenster sperrt wahlweise die anderen Fenster der Anwendung (`ModalApp`), nur eine ausgewählte Gruppe (`ModalSubset`) oder alle (`ModalAll`).
- **Schwebend (floating):** Das Fenster liegt immer über den anderen, wie eine Werkzeugpalette in einem Malprogramm. `FloatingApp` verschwindet, solange ein anderes Programm aktiv ist, `FloatingAll` bleibt über allen Fenstern aller Programme, `FloatingSubset` nur über einer Gruppe.

Die Gruppen (**Subsets**) stellt man mit `AddToSubset()` zusammen. So kann ein Dialog nur das Dokument sperren, zu dem er gehört, und die anderen Dokumente bleiben bedienbar. Look und Feel lassen sich auch ändern, während das Fenster offen ist.

### 4.3 Position, Größe und Zustand

Ein Fenster lässt sich verschieben und in der Größe ändern, absolut oder um einen Betrag, innerhalb von Mindest- und Höchstgrößen. Die Grenzen kann es auch automatisch aus dem Layout seines Inhalts übernehmen (`AutoUpdateSizeLimits`). Weitere Funktionen:

- `CenterOnScreen()` zentriert es auf dem Bildschirm, ohne unter Taskleisten zu geraten.
- `MoveOnScreen()` holt ein Fenster, das ganz oder teilweise außerhalb des Bildschirms liegt, zurück. Das hilft, wenn ein zweiter Bildschirm abgesteckt wurde.
- `Zoom()` vergrößert auf die sinnvolle Größe für den Inhalt.
- `Minimize()`, `Activate()`, `SendBehind()` und `IsFront()` steuern den Zustand und die Z-Order der Fenster.
- `DisableUpdates()` und `BeginViewTransaction()` halten das Neuzeichnen zurück, während das Programm viele Änderungen auf einmal macht. Danach erscheinen alle Änderungen gemeinsam, ohne Flackern.
- **Shortcuts:** Jedes Fenster kennt die Standard-Shortcuts (Schließen, Ausschneiden, Kopieren, Einfügen, Alles auswählen, Beenden), und Programme fügen mit `AddShortcut()` eigene hinzu. Haiku verwendet dafür die Command-Taste. Auf PC-Tastaturen ist das standardmäßig die Alt-Taste wie bei Haiku; mit `BApplication::SetCommandKey(BCommandKey::Control)` oder `NGUI_COMMAND_KEY=ctrl` wird es unter Windows und Linux die Strg-Taste, wie dort üblich (Strg+C kopiert, Alt übernimmt dann die Rolle von Control). Menüs zeigen neben ihren Shortcuts das Symbol der jeweils gewählten Taste.

### 4.4 Popups gehören zum Fenster

Menüs, Tooltips und das Bild, das beim Ziehen am Mauszeiger hängt, sind technisch kleine eigene Fenster ohne Rahmen. In NewGUI gehören sie zu dem Fenster, das sie geöffnet hat, und laufen in dessen Thread. Ein Menü kann deshalb die Views seines Fensters direkt benutzen, ohne Nachrichten über Thread-Grenzen.

### 4.5 Dialoge mit BAlert

Für Rückfragen wie „Änderungen speichern?“ gibt es `BAlert`: ein kleines Fenster mit Text, bis zu drei Buttons und einem Symbol für die Art der Meldung (Information, Idee, Warnung, Stopp). Größe, Anordnung und Abstände folgen Haikus Regeln, Enter löst den Default-Button aus, und jeder Button kann einen eigenen Shortcut haben.

Ein wichtiger Unterschied zu Haiku: **`Go()` wartet nicht.** Bei Haiku hält `Go()` das aufrufende Fenster an, bis der Benutzer gewählt hat. Das widerspricht der Regel, dass kein Fenster auf ein anderes wartet, und kann zu Verklemmungen führen. In NewGUI öffnet `Go()` den Dialog und kehrt sofort zurück. Die Wahl des Benutzers kommt später als Nachricht oder über einen Callback. Dasselbe gilt für Popup-Menüs.

<sub>Entstanden in PRs #36, #37, #52, #54, #70, #146, #147, #197, #198, #200, #201, #207–#209, #217.</sub>

---

## 5. Views: die Bausteine im Fenster

### 5.1 Eine eigene View schreiben

Jedes sichtbare Element ist eine View. Wer etwas Eigenes anzeigen will, etwa eine Grafik oder eine Spielfläche, leitet von `BView` ab und überschreibt einige Methoden:

- `Draw(canvas, bereich)` zeichnet den Inhalt;
- `MouseDown()`, `MouseMoved()`, `MouseUp()` reagieren auf die Maus;
- `KeyDown()`, `KeyUp()` reagieren auf die Tastatur;
- `FrameResized()` meldet eine neue Größe;
- `MessageReceived()` empfängt Nachrichten.

Ändert sich der Zustand, ruft die View `Invalidate()` auf. Das Fenster zeichnet sie dann im nächsten Zyklus neu.

### 5.2 Eingaben

Neben den grundlegenden Maus- und Tastaturereignissen bietet eine View:

- **Event-Masken** (`SetEventMask()`): Eine View erhält alle Mausbewegungen, auch wenn der Zeiger sie verlässt. Das ist nützlich, wenn man etwas mit gedrückter Taste zieht.
- **`GetMouse()`** fragt die aktuelle Position und die gedrückten Tasten ab.
- **Rubber-Band** (`BeginRectTracking()`): das gestrichelte Auswahlrechteck, das man mit der Maus aufzieht.
- **Mauszeiger je View** (`SetViewCursor()`): etwa der I-Beam-Zeiger über einem Eingabefeld.
- **Kontextmenü auf der Tastatur:** Die Menü-Taste der PC-Tastatur und Shift+F10 öffnen das Kontextmenü der aktiven View, wie unter Windows und den Linux-Desktops üblich.
- **Pulse** (`Pulse()`): ein regelmäßiger Aufruf für Views, die sich von selbst ändern, etwa eine Uhr. Er läuft nur, solange eine View ihn braucht, damit ein ruhendes Fenster keinen Strom verbraucht.

### 5.3 Fokus und Bedienung mit der Tastatur

Die View mit dem **Fokus** erhält die Tastatureingaben. Mit **Tab** springt der Fokus zur nächsten bedienbaren View, mit **Shift+Tab** zurück, am Ende geht es wieder von vorn los. Felder, in denen Tab selbst eine Bedeutung hat, etwa ein Texteditor, verlässt man mit **Option+Tab**. Die Option-Taste liegt auf PC-Tastaturen auf der Windows- bzw. Super-Taste. Gesperrte Controls werden übersprungen. So lässt sich jedes Fenster ohne Maus bedienen.

### 5.4 Tooltips

Ruht die Maus kurz über einer View, kann ein **Tooltip** erscheinen: ein kleines Fenster mit einem Hinweis, in der hellen Darstellung hellgelb. `SetToolTip("Speichert das Dokument")` genügt für einen Text. Ein Tooltip kann aber auch beliebige Views enthalten. Wie lange es bis zum Erscheinen dauert und wann der Tooltip wieder verschwindet, folgt Haikus Vorgaben.

### 5.5 Schrift und Farben einer View

Jede View hat eine **Schrift**. Ohne eigene Angabe nimmt sie die Schrift, die das aktuelle Aussehen vorsieht (Kapitel 11). Mit `SetFont()` bekommt sie eine eigene. Alle Controls, Listen- und Menüeinträge, Tabellen und Textfelder messen und zeichnen in der Schrift ihrer View.

Farben setzt man am besten nicht als festen Wert, sondern als **Rolle**: `SetViewUIColor(BColorWhich::PanelBackground)` heißt „die Hintergrundfarbe für Bedienfelder“. Schaltet der Benutzer auf dunkle Darstellung um, nimmt die View automatisch die dunkle Variante (Kapitel 12). Hintergrundbilder, auch gekachelt, setzt `SetViewBitmap()`.

<sub>Entstanden in PRs #35, #37, #48, #76, #81, #179, #199, #204, #206, #210–#213, #216.</sub>

---

## 6. Layout: Anordnen ohne feste Koordinaten

### 6.1 Das Problem

Man könnte jedem Button eine feste Position geben: 10 Pixel von links, 40 von oben, 80 breit. Das bricht aber schnell. Ist die Beschriftung auf Deutsch länger als auf Englisch, passt sie nicht mehr in den Button. Stellt der Benutzer eine größere Schrift ein, überlappen sich die Elemente. Und beim Vergrößern des Fensters bleibt alles links oben kleben.

### 6.2 Die Lösung: Layouts

Ein **Layout** rechnet die Positionen aus. Jedes Element nennt dafür seine **Mindest-, Wunsch- und Höchstgröße**. Ein Button will etwa so breit sein wie seine Beschriftung plus Rand, darf aber breiter werden. Das Layout verteilt den vorhandenen Platz so, dass alle Bedingungen erfüllt sind. Ändert sich eine Beschriftung, die Schrift oder die Fenstergröße, rechnet es neu. Für verwickelte Fälle, in denen Elemente sich über mehrere Spalten erstrecken, löst NewGUI wie Haiku ein kleines mathematisches Optimierungsproblem.

Es gibt mehrere Arten von Layouts:

| Layout | Anordnung |
|---|---|
| **Gruppe** (`BGroupLayout`) | in einer Zeile oder Spalte, mit Gewichten: Ein Element mit Gewicht 2 bekommt doppelt so viel zusätzlichen Platz wie eines mit Gewicht 1 |
| **Raster** (`BGridLayout`) | in Zeilen und Spalten wie eine Tabelle; Elemente können sich über mehrere Zellen erstrecken |
| **Karten** (`BCardLayout`) | mehrere Seiten übereinander, nur eine ist sichtbar, wie bei Tabs |
| **Geteilt** (`BSplitLayout`) | nebeneinander mit ziehbaren Splittern; Bereiche lassen sich zuklappen |

Dazu kommen **Glue**, ein dehnbarer Leerraum, der überschüssigen Platz aufnimmt, und **Struts**, feste Abstände. Layouts verschiedener Bereiche lassen sich aneinander ausrichten, sodass zum Beispiel die Beschriftungen zweier getrennter Formularteile eine gemeinsame Spalte bilden.

### 6.3 Der Layout-Builder

Um Layouts bequem aufzubauen, gibt es wie bei Haiku den **Layout-Builder**. Der Aufbau im Code spiegelt den Aufbau im Fenster:

```cpp
BLayoutBuilder::Group<>(window, BOrientation::Vertical)
    .SetInsets(kUseWindowInsets)              // Rand des Fensters
    .Add(std::move(message))                  // oben der Text
    .AddGroup(BOrientation::Horizontal)       // darunter eine Zeile …
        .AddGlue()                            // … mit Glue links,
        .Add(std::move(cancel))               // dann „Abbrechen“
        .Add(std::move(ok))                   // und „OK“ ganz rechts
    .End();
```

Die Abstände zwischen den Elementen und zum Fensterrand gibt man nicht in Pixeln an, sondern als Konstanten wie `kUseWindowInsets` oder `kUseDefaultSpacing`. Ihren Wert bestimmt das aktuelle Aussehen zusammen mit der Schriftgröße. Bei größerer Schrift wachsen also auch die Abstände.

<sub>Entstanden in PRs #40–#43, #49, #57, #191.</sub>

---

## 7. Controls

Controls (auch Widgets genannt) sind die vorgefertigten Bausteine, mit denen der Benutzer etwas bedient. Alle in NewGUI sind aus Haiku übertragen und verhalten sich wie dort. Sie teilen gemeinsame Eigenschaften:

- **Beschriftung, Wert und Freigabe.** Jedes Control (`BControl`) hat eine Beschriftung, einen Wert (etwa an/aus oder eine Zahl) und ist freigegeben oder gesperrt. Gesperrte Controls werden blasser gezeichnet und mit der Tastatur übersprungen.
- **Nachricht beim Bedienen.** Ändert der Benutzer den Wert, schickt das Control seine Nachricht, standardmäßig an sein Fenster. Manche schicken zusätzlich während des Bedienens laufend eine zweite Nachricht, etwa ein Slider beim Ziehen.
- **Tastatur.** Mit dem Fokus lassen sich alle Controls ohne Maus bedienen: Leertaste und Enter schalten um, Pfeiltasten ändern Werte.
- **Aussehen.** Gezeichnet wird über das aktuelle Aussehen (Kapitel 11), nicht im Control selbst. Wechselt das Aussehen, sehen alle Controls sofort anders aus.
- **Symbole.** Buttons und andere Controls können neben oder statt der Beschriftung ein Bild zeigen (`SetIcon()`). Varianten für gedrückt oder gesperrt erzeugt NewGUI auf Wunsch selbst.

### 7.1 Buttons, Checkboxen und Radio-Buttons

- **`BButton`**: Er löst eine Aktion aus oder rastet als Toggle ein. Ein Button pro Fenster kann der Default-Button sein, den Enter auslöst; er hat einen hervorgehobenen Rahmen.
- **`BCheckBox`**: an, aus oder „teilweise an“. Den dritten Zustand braucht man etwa, wenn ein übergeordnetes Kästchen für eine Gruppe steht, in der nur einige Einträge angekreuzt sind.
- **`BRadioButton`**: Von mehreren Optionen ist genau eine gewählt. Wählt man eine, gehen die anderen derselben Gruppe aus.
- **`BPictureButton`**: ein Button, der statt einer Beschriftung beliebige Zeichnungen zeigt, eine für jeden Zustand.
- **`BSwitch`** (NewGUI, nicht in Haiku): ein Schalter für an und aus, mit Beschriftung daneben, wie die Schalter von macOS. Er schaltet wie eine Checkbox per Klick, Enter oder Leertaste; wie er aussieht, bestimmt der Look, Haikus Looks zeichnen ihn als kleinen Slider.
- **`BColorWell`** (NewGUI, nicht in Haiku): ein Farbfeld wie das von macOS. Es zeigt eine Farbe; ein Klick öffnet darunter einen Picker mit Haikus `BColorControl`, und jede dort gewählte Farbe wird sofort die des Felds. Es gibt drei Stile (mit Rahmen, nur die Farbe, mit Knopf daneben); wie sie aussehen, bestimmt der Look, Haikus Looks zeichnen es als Button mit der Farbe.

### 7.2 Werte einstellen

- **`BSlider`**: waagerecht oder senkrecht, mit Skalenstrichen, Beschriftungen an den Enden und einem Füllbalken bis zum Thumb. Er lässt sich mit der Maus ziehen oder mit den Pfeiltasten verstellen.
- **`BSpinner`** und **`BDecimalSpinner`**: ein Zahlenfeld mit zwei kleinen Buttons zum Hoch- und Runterzählen. Hält man einen Button gedrückt, zählt er weiter. Man kann die Zahl auch eintippen. Ein Look kann die Buttons als Stepper übereinander zeichnen, wie macOS.
- **`BChannelSlider`**: mehrere Slider in einem Control, etwa die Kanäle eines Mischpults.
- **`BColorControl`**: eine Farbe wählen, über vier Farbverläufe (Grau, Rot, Grün, Blau) mit Eingabefeldern für die Zahlenwerte, oder als NewGUI-Erweiterung über ein Raster mit Haikus Systemfarben.

### 7.3 Auswählen

- **`BMenuField`**: ein Feld mit Beschriftung, das beim Anklicken ein Menü öffnet und die gewählte Option anzeigt; in anderen Toolkits heißt das Dropdown oder Combobox (Kapitel 8).
- **`BOptionPopUp`**: eine vereinfachte Form davon, die direkt mit benannten Optionen und Zahlenwerten arbeitet.

### 7.4 Text eingeben und anzeigen

- **`BTextControl`**: ein einzeiliges Eingabefeld mit Beschriftung, etwa für Name oder Passwort. Es schickt seine Nachricht, wenn der Benutzer Enter drückt oder das Feld mit geändertem Inhalt verlässt (Kapitel 10).
- **`BStringView`**: eine einfache Beschriftung. Passt sie nicht, kürzt sie sich auf Wunsch mit „…“ (Abschnitt 10.3).
- **`BStatusBar`**: ein Fortschrittsbalken mit Beschriftung, etwa „Kopiere … 42 %“.

### 7.5 Gliedern und Ordnen

- **`BBox`**: ein Rahmen um eine Gruppe von Elementen, mit einer Überschrift. Die Überschrift kann auch ein Control sein, etwa eine Checkbox, die die ganze Gruppe ein- und ausschaltet.
- **`BSeparatorView`**: eine Trennlinie, wahlweise mit Beschriftung.
- **`BTabView`**: Tabs wie bei Karteikarten. Die Tabs können oben, unten, links oder rechts stehen; seitliche Beschriftungen sind gedreht.
- **`BScrollView`** mit **`BScrollBar`**: Scrollbars für Inhalte, die größer als der sichtbare Bereich sind. Es gibt einen proportionalen Thumb, Pfeile an beiden Enden und auf Wunsch doppelte Pfeile, außerdem das Mausrad. Ein Look kann die Scrollbars wie macOS über den Inhalt legen, wo sie nur beim Scrollen oder unter der Maus erscheinen und dann ausblenden; die Anwendung kann den Stil auch selbst wählen.
- **`BSplitView`**: zwei oder mehr Bereiche mit einem ziehbaren Splitter dazwischen, etwa eine Ordnerliste links und eine Dateiliste rechts.

Ein Look kann Boxen und den Inhalt von Tab-Ansichten als **gefüllte Fläche** zeichnen, wie macOS (`ControlLook::GroupBackground()`). Die Controls darin liegen dann auf dieser Fläche, und die Überschrift einer Box steht über ihr statt auf dem Rahmen. Haikus Looks zeichnen wie gewohnt nur den Rahmen.

Ein Look kann außerdem die **Tabs einer Tab-Ansicht** mittig anordnen und den Rahmen des Inhalts durch ihre Mitte laufen lassen, wie das Segmented Control über der Tab-Ansicht von macOS (`ControlLook::TabBar()`). Das Label des gewählten Tabs erfährt er als aktiviert.

Ein Look kann außerdem **runde Ecken** haben: an geöffneten Menüs und, mit seinem Fensterrahmen, am Inhalt des Fensters, dazu einen Schatten um den Rahmen und um geöffnete Menüs, durch den Klicks an das Fenster darunter gehen (wo das Fenstersystem das kann). Er kann die gewählten Zeilen von Listen selbst zeichnen, über die ganze Zeile und je nachdem, ob die Liste den Fokus hat, und die Winkel von Gliederungen, die Zeilen höher machen und ihren Text einrücken und die Spaltenköpfe von Tabellen zeichnen. Eine Liste, die die Anwendung als Seitenleiste markiert (`BListView::SetSidebar()`), kann er anders zeichnen, wie die Source List von macOS. In Menüs bestimmt er die Ränder der Einträge und zeichnet den Haken eines markierten Eintrags. Sein Fensterrahmen kann das Fenster an allen Rändern vergrößern lassen, wie bei macOS. Die Auswahl in Textfeldern kann er farbig hinterlegen statt sie zu invertieren, und die Beschriftung eines Menüfelds bei offenem Menü unverändert lassen. Wo das Fenstersystem es kann (macOS), lässt er geöffnete Menüs aus einem Material sein, durch das verwischt scheint, was dahinter liegt, wie das Glas der Menüs von macOS; seinen Schatten zeichnet er dann nur neben das Menü.

Auch **Maße und Teile** einiger Controls kann ein Look bestimmen, wo Haiku feste Werte hat: die Höhe von Buttons, Menüfeldern, Textfeldern und Tabs, den Abstand des Texts im Textfeld, Scrollbars ohne Pfeile und einen eigenen Rahmen für die Seiten einer Tab-Ansicht. Haikus Looks bleiben bei Haikus Maßen.

<sub>Entstanden in PRs #44–#50, #61, #170–#173, #176, #180.</sub>

---

## 8. Menüs

Ein Menü ist eine Liste von Befehlen, die sich bei Bedarf öffnet. NewGUI hat alle Formen, die Haiku kennt.

- **Menüleiste** (`BMenuBar`): die Leiste oben im Fenster mit „Datei“, „Bearbeiten“ und so weiter. Ein Klick öffnet ein Menü, und solange die Maustaste gedrückt bleibt, kann man durch die Menüs fahren. Menüs können Untermenüs, Trennlinien, Haken (für Optionen, die an oder aus sind) und gesperrte Einträge haben.
- **Kontextmenü** (`BPopUpMenu`): das Menü, das an der Mausposition erscheint, meist nach einem Klick mit der rechten Maustaste. Auf der Tastatur öffnen es die Menü-Taste und Shift+F10.
- **Dropdown** (`BMenuField`): siehe Abschnitt 7.3.

Jeder Menüeintrag kann einen **Shortcut** haben, der ihn auslöst, ohne dass das Menü offen ist (etwa Alt+S für „Speichern“). Mit einem unterstrichenen Buchstaben, dem **Trigger**, wählt man ihn im offenen Menü per Tastatur. Die Pfeiltasten bewegen sich durch die Menüs, Escape schließt sie.

Darüber hinaus:

- **Lange Menüs**, die nicht auf den Bildschirm passen, bekommen oben und unten kleine Pfeile zum Weiterblättern.
- **Zu schmale Menüleisten:** Passen nicht alle Menüs in die Leiste, erscheint am rechten Ende ein Eintrag „»“, der die übrigen anbietet. Haiku schneidet die überzähligen Menüs einfach ab.
- **Dynamische Menüs** legen ihre Einträge erst beim Öffnen an, etwa die Liste der zuletzt geöffneten Dateien.
- **Menü-Builder:** Wie das Layout lassen sich Menüs übersichtlich im Code beschreiben:

  ```cpp
  BLayoutBuilder::Menu<>(menuBar)
      .AddMenu("Datei")
          .AddItem("Öffnen…", kOpen, 'O')
          .AddSeparator()
          .AddItem("Beenden", kQuitRequested, 'Q')
      .End();
  ```

- **macOS:** Auf dem Mac stehen Menüs nicht im Fenster, sondern in der Leiste am oberen Bildschirmrand. NewGUI überträgt die Menüleiste des aktiven Fensters automatisch dorthin, mit Untermenüs, Haken und Cmd-Shortcuts, und ergänzt das auf dem Mac übliche Programmmenü mit „Über“, „Dienste“, „Ausblenden“ und „Beenden“.

<sub>Entstanden in PRs #51–#57, #66, #129, #178, #179, #190.</sub>

---

## 9. Listen und Tabellen

### 9.1 Einfache Listen und Bäume

**`BListView`** zeigt Einträge untereinander, etwa eine Liste von Namen. Der Benutzer wählt einen Eintrag per Klick oder Pfeiltaste. Ist Mehrfachauswahl erlaubt, erweitert er die Auswahl mit Shift oder nimmt mit der Command-Taste einzelne Einträge dazu oder heraus. Ein Doppelklick oder Enter löst den Eintrag aus. Einträge sind eigene Objekte (`BListItem`, für Text `BStringItem`); eigene Eintragsarten zeichnen beliebige Inhalte. Einträge lassen sich mit der Maus herausziehen, etwa um sie in eine andere Liste zu verschieben.

**`BOutlineListView`** zeigt eine Baumstruktur wie die Ordner im Dateimanager. Einträge mit Untereinträgen haben ein kleines Dreieck zum Auf- und Zuklappen. Mit der Tastatur klappt Pfeil rechts auf und Pfeil links zu.

### 9.2 Tabellen mit Spalten

**`BColumnListView`** zeigt Daten in Spalten mit Überschriften, wie die Detailansicht eines Dateimanagers oder ein E-Mail-Postfach:

- **Sortieren:** Ein Klick auf eine Überschrift sortiert nach dieser Spalte, ein zweiter in umgekehrter Richtung. Mit Shift kommt eine weitere Spalte als zweites Sortierkriterium hinzu.
- **Spalten anpassen:** Spalten lassen sich mit der Maus umordnen, breiter oder schmaler ziehen und ausblenden. Ein Doppelklick auf den Rand passt die Breite an den Inhalt an. Ein Rechtsklick auf die Überschriften öffnet ein Menü zum Ein- und Ausblenden.
- **Zustand merken:** Die Anordnung lässt sich speichern und beim nächsten Start wiederherstellen (`SaveState()`, `LoadState()`).
- **Hierarchie:** Zeilen können Unterzeilen haben, die sich auf- und zuklappen lassen.
- **Feldtypen** für Text, Datum, Dateigröße, Zahl, Fortschrittsbalken und Bild. Eigene Typen sind möglich.
- **Ziehen und Ablegen:** Zieht der Benutzer eine Zeile, ruft die Liste `InitiateDrag()` auf; dort kann die Anwendung das Ziehen beginnen, etwa die Dateien eines Archivs in den Dateimanager. Was auf den Zeilen abgelegt wird (Zeilen, Dateien aus anderen Programmen), bekommt sie über `MessageDropped()` mitsamt der Stelle. Eine Auswahl aus mehreren Zeilen bleibt beim Ziehen erhalten.

Die API folgt der von Haiku, der Code ist aber eine Neuentwicklung. Haikus Fassung steht unter einer anderen Lizenz als der Rest von Haiku (Open Tracker License), und NewGUI soll vollständig unter der MIT-Lizenz bleiben.

<sub>Entstanden in PRs #63, #64, #113–#115, #174, #190, #212, #213.</sub>

---

## 10. Text

### 10.1 Warum Text schwierig ist

Text auf den Bildschirm zu bringen, klingt einfach, ist es aber nicht. Ein Toolkit muss unter anderem diese Aufgaben lösen:

- **Shaping:** Aus einer Folge von Zeichen werden **Glyphen**, die Bildchen einer Schrift. Das ist oft keine 1:1-Zuordnung. Im Arabischen hat jeder Buchstabe je nach Position im Wort eine andere Form, viele Schriften verbinden „f“ und „i“ zu einer Ligatur „ﬁ“, und Buchstabenpaare wie „AV“ rücken enger zusammen (Kerning). Diese Arbeit erledigt in NewGUI die Bibliothek **HarfBuzz**, die auch Firefox, Chrome und Android verwenden.
- **Umbrechen:** Wo darf eine Zeile enden? Im Deutschen meist nach einem Leerzeichen, im Chinesischen fast zwischen jedem Zeichen, nach einem Bindestrich unter Umständen. Die Regeln stehen im Unicode-Standard (UAX #14). NewGUI wendet sie über die Bibliothek **libunibreak** an.
- **Was ist ein Zeichen?** Ein „é“ kann im Speicher aus zwei Teilen bestehen, einem „e“ und einem Akzent, ein Familien-Emoji aus sieben. Für den Benutzer ist es trotzdem ein Zeichen: Der Text-Cursor darf nicht mitten hinein springen, und Löschen entfernt es ganz. Solche wahrgenommenen Zeichen heißen **Grapheme** (Unicode UAX #29, ebenfalls über libunibreak).
- **Schreibrichtung:** Arabisch und Hebräisch werden von rechts nach links geschrieben, Zahlen darin aber von links nach rechts, und oft steht beides mit lateinischem Text in einer Zeile. Den Algorithmus, der die richtige Reihenfolge auf dem Bildschirm bestimmt (Unicode UAX #9), führt die Bibliothek **SheenBidi** aus. NewGUI erkennt die Richtung eines Absatzes automatisch. Auch Text-Cursor, Pfeiltasten, Mausklicks und Auswahl verhalten sich in gemischtem Text so, wie man es auf dem Bildschirm erwartet.
- **Fehlende Zeichen:** Keine Schrift enthält alle Zeichen der Welt. Fehlt eines, nimmt NewGUI es aus einer anderen Schrift, ohne dass ein Kästchen erscheint. Erst werden die mitgelieferten Schriften durchsucht, dann die des Systems: unter Linux über **fontconfig**, unter Windows über **DirectWrite**, unter macOS über **CoreText**. So erscheinen chinesische, japanische oder koreanische Zeichen in der Schrift, die der Benutzer für seine Sprache eingestellt hat.

### 10.2 Schriften

NewGUI bringt seine wichtigsten Schriften selbst mit, damit eine Anwendung auf jedem System gleich aussieht: **Noto Sans** (normal und fett), **Noto Sans Mono** sowie **Liberation Sans** und **Liberation Mono**, alle unter der freien SIL Open Font License. Liberation ähnelt den Schriften des alten BeOS und wird deshalb im BeOS-Aussehen verwendet (Kapitel 11).

Die Klasse **`BFont`** beschreibt eine Schrift mit Familie, Schnitt (normal, fett, kursiv) und Größe. Sie misst Texte (Breite, Höhe, Umrisse einzelner Zeichen) und kürzt zu lange Texte mit „…“ an der gewünschten Stelle. Weitere Fähigkeiten:

- **Spacing** und **False Bold:** wie dicht der Text gesetzt und wie kräftig er gezeichnet wird (Abschnitt 10.3).
- **Eigene Schriftdateien:** Mit `LoadFont()` lädt ein Programm Schriften aus einer Datei oder aus dem Speicher; mit `UnloadFont()` gibt es sie wieder frei.
- **Abdeckung:** `Blocks()` und `IncludesBlock()` sagen, welche Unicode-Bereiche eine Schrift abdeckt, etwa „enthält Kyrillisch“.

### 10.3 Besondere Darstellungen von Text

Neben Schrift, Größe und Farbe kennt NewGUI einige Arten, Text darzustellen, die Haikus Bedienelemente und Looks brauchen. Sie wirken überall, wo Text gezeichnet wird: auf dem Bildschirm, in Screenshots und im SVG- und PDF-Export.

**Kürzen mit Auslassungszeichen.** Passt ein Text nicht in den vorhandenen Platz, kürzt `BFont::TruncateString()` ihn mit „…“. Wo gekürzt wird, bestimmt der Aufrufer: am Ende („Langer Te…“), am Anfang („…nger Text“) oder in der Mitte („Lang…Text“). Die Mitte eignet sich für Dateipfade, bei denen Anfang und Dateiname wichtig sind. Menüeinträge, Statusbalken und die Textspalten von `BColumnListView` kürzen auf diese Weise von selbst, `BStringView` auf Wunsch (`SetTruncation()`). Das Layout-Lint meldet gekürzte Texte, damit ein zu enges Layout nicht unbemerkt bleibt (Kapitel 21).

**Spacing.** `BFont::SetSpacing()` legt fest, wie dicht die Zeichen gesetzt werden:

| Spacing | Wirkung |
|---|---|
| `String` (Voreinstellung) | normaler Satz mit Kerning und Ligaturen: „AV“ rückt zusammen, „fi“ wird zu einer Glyphe |
| `Char` | jedes Zeichen mit seiner eigenen Breite, ohne Kerning und Ligaturen |
| `Bitmap`, `Fixed` | wie `Char`, aber jede Breite auf ganze Pixel gerundet; gut für Spalten, die genau untereinander stehen sollen |

Haikus Voreinstellung ist `Bitmap`. NewGUI bleibt bei `String`, damit bestehende Texte und Referenzbilder gleich bleiben.

**False Bold.** Manche Schriften haben keinen fetten Schnitt, und manchmal soll Text nur ein wenig kräftiger erscheinen als normal. Dafür gibt es **False Bold** („falsches Fett“): `BFont::SetFalseBoldWidth(0.5)` verdickt jede Glyphe auf jeder Seite um einen halben Pixel. Technisch zeichnet das Backend die Glyphe gefüllt und zusätzlich mit einer Kontur der doppelten Breite. Skia, Blend2D und der SVG-Export (als `stroke`) setzen das gleich um. Die Abstände zwischen den Zeichen bleiben dabei, wie sie sind. Ein Text wird also nicht breiter und das Layout verschiebt sich nicht. Das unterscheidet False Bold von einem echten fetten Schnitt, dessen Zeichen breiter sind.

**Halo um Beschriftungen.** Eine Beschriftung auf einem unruhigen Hintergrund, etwa auf einem Foto oder einem Desktop-Hintergrundbild, ist schwer zu lesen. Haiku löst das für die Symbolbeschriftungen auf seinem Desktop mit einem **Halo**, einem Lichthof um die Schrift. NewGUI übernimmt das als Zustand `ControlState::LabelHalo`, den ein Programm beim Zeichnen einer Beschriftung über den Look setzt. Die Farbe des Hintergrunds gibt es dabei mit an. Je nach Hintergrund zeichnet der Look:

- auf **hellem** Hintergrund schwarze Schrift über einem weißen Schein. Der Schein besteht aus zwei halbtransparenten, mit False Bold verdickten Kopien der Schrift;
- auf **dunklem** Hintergrund weiße Schrift mit einem dünnen schwarzen Umriss und einem schwarzen Schatten, der einen Pixel nach rechts unten versetzt ist.

Die Zahlenwerte (Breiten und Deckkraft) stammen aus Haikus `DrawLabel()`. Der BeOS-, der Haiku- und der Flat-Look zeichnen den Halo gleich. Mit `ControlState::IgnoreOutline` lässt er sich abschalten. Die Controls von NewGUI setzen `LabelHalo` nie, weil sie auf ruhigen Flächen stehen. Gedacht ist der Zustand für eigene Views, die Text über Bilder legen.

**Gedrehter Text.** Glyph-Runs lassen sich in Vierteldrehungen drehen, also um 90°, 180° oder 270° (`Canvas::SetTextTurn()`). `BTabView` nutzt das für Tabs am linken und rechten Rand: Links liest man die Beschriftung von unten nach oben, rechts von oben nach unten, wie bei Haiku. Beliebige Winkel gibt es nicht (Kapitel 25).

**Passwörter.** Im Passwortmodus misst und zeichnet das Textlayout jedes Zeichen als „•“, intern bleibt der echte Text erhalten (Abschnitt 10.4).

### 10.4 Textfelder und Editoren

**`BTextView`** ist ein vollständiger Texteditor als Baustein. Er bietet alles, was man von einem Textfeld erwartet:

- Schreiben, Löschen, Markieren mit Maus und Tastatur; Doppelklick markiert ein Wort, Dreifachklick eine Zeile;
- automatischen Zeilenumbruch, Ausrichtung links, rechts oder zentriert, Tabulatoren, Einzüge;
- Ausschneiden, Kopieren und Einfügen über die Zwischenablage;
- **Rückgängig und Wiederherstellen**;
- ein **Kontextmenü** mit diesen Befehlen, bei dem nur verfügbar ist, was gerade sinnvoll ist;
- **formatierten Text** mit verschiedenen Schriften, Größen und Farben in einem Dokument;
- **Drag & Drop** markierter Textstellen, innerhalb des Feldes (verschieben) und zu anderen Programmen (kopieren);
- automatisches **Scrollen**, wenn man beim Markieren über den Rand hinauszieht;
- **Input Methods** (IME): Über sie geben Benutzer chinesische, japanische oder koreanische Schrift ein, indem sie Silben tippen und dann aus Vorschlägen wählen. Der noch unfertige Text erscheint dabei unterstrichen im Feld;
- einen **Passwortmodus**, der jedes Zeichen als „•“ zeigt und Kopieren verhindert. Der Klartext erscheint auch nie in Aufzeichnungen (Kapitel 20) oder bei Screenreadern (Kapitel 17);
- ein Feld, das mit seinem Text **mitwächst**, wie beim Umbenennen einer Datei im Dateimanager.

**`BTextControl`** ist die einzeilige Form mit Beschriftung, das typische Formularfeld (siehe Abschnitt 7.4).

<sub>Entstanden in PRs #38, #39, #58–#62, #67, #68, #85–#89, #106, #156, #167–#169, #192, #193, #204, #213–#215.</sub>

---

## 11. Das Aussehen: Looks und Fensterrahmen

### 11.1 Was ein Look ist

Wie ein Button aussieht, entscheidet in NewGUI nicht der Button selbst. Er beauftragt einen **Look** (Klasse `ControlLook`): „Zeichne einen Button-Rahmen in diesem Rechteck, gedrückt, mit Fokus“. Der Look entscheidet über Farben, Verläufe, Rundungen und Abstände. In anderen Toolkits heißt das Theme oder Skin. Weil alle Controls über denselben Look zeichnen, wirkt die Oberfläche einheitlich, und ein Wechsel des Looks ändert alles auf einmal.

### 11.2 Die drei eingebauten Looks

| Look | Aussehen | Schrift |
|---|---|---|
| **`be`** (Voreinstellung) | das klassische BeOS: flächig, mit hellen und dunklen Kanten, die einen leichten 3D-Effekt ergeben | Liberation Sans und Mono |
| **`haiku`** | der heutige Standard von Haiku: weiche Farbverläufe, abgerundete Ecken | Noto Sans |
| **`flat`** | Haikus flache Variante: ohne Verläufe, schlicht | Noto Sans |

Alle drei sind **Zeile für Zeile aus Haiku übertragen**. Damit das geht, enthält NewGUI eine interne **Kompatibilitätsschicht**: Sie stellt dem übertragenen Code die gewohnte Haiku-Umgebung bereit, mit Haikus Rechtecken, Farbtypen und Zeichenbefehlen, und übersetzt alles in die Zeichenbefehle der Canvas. Die Schicht ist für Anwendungen unsichtbar. Der Vorteil: Der Code der Looks bleibt dem Original so nah, dass Verbesserungen aus Haiku leicht zu übernehmen sind. Wo NewGUI bewusst abweicht, ist die Stelle im Code markiert und dokumentiert.

### 11.3 Looks wechseln

- **Beim Start:** `NGUI_CONTROL_LOOK=haiku` startet eine Anwendung im Haiku-Look.
- **Zur Laufzeit:** `LookRegistry::Default().SetCurrent("flat")` wechselt den Look aller Fenster sofort. Haiku kann das nicht, weil dort andere Threads noch das alte Look-Objekt benutzen könnten. In NewGUI übernimmt jedes Fenster den Look zu Beginn jedes Zeichenvorgangs neu, so ist der Wechsel sicher.
- **Pro Fenster:** `BWindow::SetControlLook()` gibt einem einzelnen Fenster einen eigenen Look, etwa für eine Vorschau in einem Einstellungsdialog.

### 11.4 Eigene Looks als Plugins

Weitere Looks lassen sich als **Plugins** nachrüsten, ohne NewGUI neu zu bauen. Ein Plugin ist eine Shared Library (`.so`, `.dll`), die einen Look bereitstellt, auf Wunsch mit eigenem Fensterrahmen (Abschnitt 11.5). NewGUI lädt Plugins auf ausdrücklichen Wunsch des Programms oder aus den Verzeichnissen, die die Umgebungsvariable `NGUI_LOOK_PATH` nennt. Weil C++-Bibliotheken nur zusammenpassen, wenn sie mit demselben Compiler und derselben Version gebaut wurden, prüft NewGUI beim Laden eine Versionsnummer und einen **Build-Key**. Ein unpassendes Plugin wird abgelehnt, statt das Programm abstürzen zu lassen.

### 11.5 Fensterrahmen im Stil des Looks

Normalerweise zeichnet das Betriebssystem die Rahmen der Fenster, also Titelleiste und Buttons zum Schließen und Vergrößern. Auf Wunsch übernimmt NewGUI das selbst, im Stil des Looks (`BApplication::SetWindowFrames(BWindowFrames::Look)` oder `NGUI_WINDOW_FRAMES=look`). Im BeOS-Look sieht man dann den berühmten **gelben Tab**, der nur so breit ist wie der Fenstertitel. Für jeden Look ist der passende Rahmen aus Haiku übertragen. Wie unter Haiku lässt sich der Rahmen auch getrennt vom Look der Controls wählen, etwa Haikus Controls in einem Fenster mit macOS-Titelleiste: `BApplication::SetWindowFrames(BWindowFrames::Look, "mac-liquid-glass")` oder `NGUI_WINDOW_FRAMES=look:mac-liquid-glass`.

Den Rahmen liefert der Look (`ControlLook::CreateWindowDecorator()`), auch ein Look außerhalb von NewGUI oder aus einem Plugin. Er implementiert die öffentliche Schnittstelle `WindowDecorator`: Titelleiste, Ränder und Buttons zum Schließen, Zoomen und Minimieren, die er bei Bedarf erst zeigt, wenn die Maus darüber ist, wie unter macOS. Ein Look ohne eigenen Rahmen behält den des Betriebssystems.

Der Tab und die Ränder verschieben das Fenster, die Ecke unten rechts ändert die Größe; das übernimmt das Fenstersystem selbst. Haikus Gleiten des Tabs mit Shift und die Größenänderung an jedem Rand mit der rechten Maustaste gibt es nur headless, wo das Fenster die Klicks selbst bekommt. Damit der Bereich neben dem schmalen Tab transparent ist, braucht das Fenstersystem transparente Fenster. Das geht unter Wayland, Windows und macOS sowie unter X11, wenn dort ein Compositor läuft. Wo es nicht geht, bleibt der Rahmen des Betriebssystems.

<sub>Entstanden in PRs #17, #22–#26, #96, #98, #99, #116–#118, #143–#145, #156, #194.</sub>

---

## 12. Farben, Hell und Dunkel

### 12.1 Farben nach Rolle

Statt fester Farben verwendet NewGUI wie Haiku **UI-Farben**: benannte Rollen wie „Hintergrund von Bedienfeldern“, „Text in Menüs“, „Hintergrund markierter Listeneinträge“ oder „Fokusrahmen“. Eine **Palette** ordnet jeder Rolle eine Farbe zu. Views und Looks fragen die Rolle ab, nicht die Farbe. Ändert sich die Palette, bekommt jedes Fenster und jede View eine Nachricht und zeichnet sich in den neuen Farben neu.

### 12.2 Hell und Dunkel

NewGUI bringt Haikus helle und dunkle Palette mit und folgt standardmäßig der Einstellung des Betriebssystems. Schaltet der Benutzer im System auf dunkle Darstellung um, wechselt die Anwendung sofort mit. Ein Programm kann das Schema auch festlegen (`BApplication::SetColorScheme()`, `NGUI_COLOR_SCHEME=light|dark|system`).

Ein Look kann statt Haikus Paletten **eigene Farben** mitbringen (`ControlLook::Colors()`), hell und dunkel, so wie er seine Schriften nennt. Ist er der Look der Anwendung, gelten seine Farben; wechselt sie den Look, wechseln die Farben mit. Hell und dunkel und die Akzentfarbe des Systems folgen weiterhin dem Betriebssystem, die Akzentfarbe rechnet der Look nach seinen eigenen Regeln ein. Soll die Anwendung die Akzentfarbe des Looks behalten statt der des Systems, etwa damit der macOS-Look auch unter Linux und Windows sein Blau zeigt, schaltet sie das ab (`BApplication::SetAccentColor(BAccentColor::Look)`, `NGUI_ACCENT_COLOR=look`). Eine eigene Akzentfarbe, die in jedem Farbschema gilt und jeden Wechsel im System übersteht, setzt sie mit `BApplication::SetAccentColor(farbe)` oder `NGUI_ACCENT_COLOR=#rrggbb`.

### 12.3 Akzentfarbe

Viele Systeme lassen den Benutzer eine **Akzentfarbe** wählen, die für Hervorhebungen verwendet wird. NewGUI übernimmt sie: unter Linux aus den Einstellungen des Desktops, unter Windows und macOS aus den Systemeinstellungen. Aus ihr leitet es mit den Formeln aus Haikus Appearance-Einstellungen die Farben für Fortschrittsbalken, Markierungen und den Fokusrahmen ab. Auch Änderungen der Akzentfarbe kommen sofort an.

### 12.4 Lineares Mischen

Wie in Abschnitt 3.8 beschrieben, mischt NewGUI halbtransparente Farben standardmäßig wie Haiku in den gespeicherten Werten. Mit `BApplication::SetBlending(gfx::Blending::Linear)` oder `NGUI_BLENDING=linear` mischt die ganze Oberfläche in linearem Licht, sofern Skia zeichnet (Abschnitt 3.5). Schatten und Antialiasing wirken dann gleichmäßiger. Icons werden immer linear gemischt, damit sie genau so hell erscheinen wie unter Haiku.

<sub>Entstanden in PRs #148–#150, #154, #155.</sub>

---

## 13. Bilder, Icons, Dateitypen und Mauszeiger

### 13.1 Bitmaps

Ein **`BBitmap`** ist ein Rasterbild im Speicher, also ein Rechteck aus Pixeln. NewGUI unterstützt die meisten Pixelformate von Haiku, von 32 Bit mit Alphakanal über 24, 16 und 15 Bit bis zu 8 Bit Graustufen und 1 Bit Schwarzweiß, und wandelt zwischen ihnen um. Formate mit Farbtabelle (CMAP8), mit 48 oder 64 Bit und YUV gibt es nicht. Bitmaps dienen als Icons, Hintergründe und Ziehbilder. Auch Screenshots von Fenstern landen in Bitmaps (Kapitel 19).

### 13.2 Vektor-Icons

Icons speichert NewGUI als **SVG**, ein Vektorformat: Formen statt Pixel, beliebig skalierbar. Haiku hat ein eigenes, sehr kompaktes Vektorformat (HVIF). Statt dieses zu übertragen, liegen **Haikus 708 Icons** in NewGUI als SVG vor. Gezeichnet werden sie von der Bibliothek **lunasvg**.

Eine Besonderheit von Haikus Icons ist das **Level of Detail** (LOD): Ein Ordner-Icon zeigt in großer Darstellung feine Linien und Schatten, in 16 × 16 Pixeln nur die Grundform, damit es nicht verschwimmt. NewGUI wertet das Level of Detail für die tatsächlich gezeichnete Größe aus.

Die Icons, die NewGUI selbst zeigt, etwa in Dialogen und Benachrichtigungen, sind in die Bibliothek eingebaut. Die übrigen holt ein Programm mit `BIconUtils::GetSystemIcon("Folder_generic")` aus einem Icon-Verzeichnis. Beliebige eigene SVG-Dateien zeichnet `BIconUtils::GetVectorIcon()`.

### 13.3 Dateitypen und ihre Icons

Haiku kennt den Typ jeder Datei als **MIME-Typ**, etwa `text/plain` oder `image/png`. NewGUI bringt Haikus Typdatenbank mit, 177 Typen mit Beschreibung und üblichen Dateiendungen. `BMimeType::GuessMimeType()` erkennt den Typ am Dateinamen. `BIconUtils::GetFileIcon()` liefert für jede Datei das Icon, das Haikus Dateimanager zeigen würde: Ordner, Laufwerk, Programm, Verknüpfung, das Icon ihres Typs oder ersatzweise das ihrer Typfamilie. So kann eine Anwendung eigene Dateilisten mit passenden Icons zeigen.

### 13.4 Formen und Zeichnungen

- **`BShape`** beschreibt beliebige Umrisse aus Linien, Bögen und Kurven, **`BPolygon`** Vielecke. Beide lassen sich füllen oder umranden.
- **`BPicture`** ist eine aufgezeichnete Zeichnung, die sich beliebig oft wiedergeben lässt, etwa für die Zustände eines `BPictureButton`. In NewGUI ist sie einfach eine DisplayList.

### 13.5 Mauszeiger

Der Mauszeiger (englisch Cursor, Klasse **`BCursor`**) zeigt, wo die Maus steht und was ein Klick dort bewirkt: ein Pfeil zum Auswählen, eine Hand über einem Link, ein Doppelpfeil am Rand eines Splitters. Ein `BCursor` entsteht auf eine von vier Arten, in vier Formaten.

**1. Systemzeiger nach Kennung.** `BCursor(BCursorID::IBeam)` wählt einen der 29 Standardzeiger, die Haiku kennt (`BCursorID`, mit Haikus Zahlenwerten). Dafür bringt NewGUI keine Bilder mit. Die Plattformschicht nimmt den passenden Zeiger des Betriebssystems, unter SDL3 über `SDL_CreateSystemCursor()`. Die Zeiger sehen deshalb so aus, wie der Benutzer es von seinem System kennt: unter Windows wie unter Windows, unter macOS wie unter macOS, unter Linux wie im eingestellten Zeigerthema des Desktops. Haikus eigene Zeigerbilder erscheinen dabei nicht; wer sie zeigen will, zeichnet sie aus SVG (Punkt 4).

Nicht für jeden Haiku-Zeiger hat SDL ein Gegenstück. Dann zeigt NewGUI den nächstliegenden:

| Haiku-Zeiger (`BCursorID`) | angezeigt als |
|---|---|
| `SystemDefault` | Pfeil |
| `IBeam`, `IBeamHorizontal` | Textzeiger (I-Beam) |
| `CrossHair` | Fadenkreuz |
| `FollowLink` | zeigende Hand |
| `Move`, `Grab`, `Grabbing` | Verschiebe-Zeiger |
| `NotAllowed` | „nicht erlaubt“ |
| `Progress` | Pfeil mit Wartesymbol |
| die zwölf `Resize…`-Zeiger | die passenden Doppelpfeile für Ränder und Ecken |
| `NoCursor` | kein sichtbarer Zeiger (ein durchsichtiges Pixel) |
| `ContextMenu`, `Copy`, `Help`, `ZoomIn`, `ZoomOut`, `CreateLink` | Pfeil, weil SDL dafür keinen Zeiger hat |

**2. Eigenes Bild aus einem `BBitmap`.** `BCursor(bitmap, hotspot)` macht aus einem beliebigen Bild einen Zeiger, etwa einen Pinsel in einem Malprogramm. Der **Hotspot** ist der Pixel, der „zeigt“, bei einem Pinsel also die Spitze. Das Bitmap darf jeden Farbraum haben, den `BBitmap` kennt (bei Haiku nur 32 Bit RGBA oder 8 Bit mit Farbtabelle). NewGUI wandelt es beim Erzeugen in ein RGBA-Bild um, mit 8 Bit je Kanal, Alphakanal und nicht vormultipliziert. Dieses Bild geht an das Betriebssystem, unter SDL3 über `SDL_CreateColorCursor()`. Die Größe ist frei, halbtransparente Kanten und Schatten bleiben erhalten. Spätere Änderungen am Bitmap wirken nicht auf den Zeiger, weil er eine Kopie der Pixel hält.

**3. BeOS-Zeigerdaten.** `BCursor(daten)` nimmt das alte Format von BeOS R5, damit Code aus BeOS- und Haiku-Programmen unverändert funktioniert. Es besteht aus genau 68 Bytes: der Größe 16, der Farbtiefe 1, der Position des Hotspots, 32 Bytes Farbe (je Pixel ein Bit, 1 für Schwarz) und 32 Bytes Maske (1 für sichtbar). Das ergibt einen schwarz-weißen Zeiger mit 16 × 16 Pixeln. NewGUI rechnet ihn ebenfalls in ein RGBA-Bild um. Daten in anderer Form lehnt `InitCheck()` ab.

**4. Aus SVG, mit dem Hotspot in der Datei.** `BCursor::FromSvg(svg, scale)` zeichnet einen Zeiger aus einer SVG-Datei. So bleibt er auf jedem Bildschirm scharf, weil er für jede Pixeldichte neu gezeichnet werden kann. Der Hotspot steht in der SVG-Datei selbst, als Kreis mit dem Radius 0, der nichts zeichnet:

```xml
<svg xmlns="http://www.w3.org/2000/svg" width="22" height="22" viewBox="0 0 44 44">
  <path d="M2 2L2 34L24 24Z"/>
  <circle id="ngui.hotspot" cx="3" cy="3" r="0"/>
</svg>
```

- **Größe:** die Breite und Höhe der SVG-Datei mal `scale`, auf ganze Pixel aufgerundet; `scale` ist 1 auf einem normalen Bildschirm und 2 auf einem mit doppelter Pixeldichte. Größer als 512 Pixel je Richtung wird ein Zeiger nicht.
- **Hotspot:** der Mittelpunkt des Kreises `ngui.hotspot` (`BCursor::kSvgHotspotId`), angegeben in den Einheiten der SVG-Datei. Transformationen von Gruppen und der `viewBox` werden mitgerechnet, sodass der Hotspot bei jeder Größe auf demselben Punkt der Zeichnung liegt. Fehlt der Kreis, ist es das Pixel oben links. Legt man den Kreis in die Mitte des gemeinten Pixels, wie im Beispiel, trifft er auch bei vergrößerter Darstellung das richtige.
- **Zeichnen:** Gezeichnet wird mit dem Icon-Renderer (Abschnitt 13.2), ohne ihn gibt es keinen Zeiger. `cx` und `cy` sind Zahlen, wahlweise mit `px`; Prozentangaben und andere Einheiten lehnt `FromSvg()` als Fehler ab, ebenso eine Datei, die sich nicht lesen lässt.

**Haikus Zeiger als SVG.** Im Verzeichnis `data/cursors/haiku/` liegen Haikus 29 Zeiger als SVG, in `cursor-22px/` so zugeschnitten, wie Haikus app_server sie zeigt (22 × 22 Pixel). 28 davon tragen den Kreis `ngui.hotspot` mit Haikus Hotspot; nur `VerticalText` hat keinen, weil er kein Zeiger des app_servers ist. Gesetzt werden die Kreise von `tools/set_hotspots.py` aus `hotspots.json`. Ein Programm, das wie Haiku aussehen soll, kann damit Haikus eigene Zeiger zeigen statt der des Betriebssystems:

```cpp
const std::expected<BCursor, Error> crossHair = BCursor::FromSvg(crossSvg, 2);
if (crossHair.has_value())
    canvasView->SetViewCursor(*crossHair);
```

**Wo welcher Zeiger gilt.** `BView::SetViewCursor()` legt den Zeiger fest, der erscheint, solange die Maus über einer View steht. Wie bei Haiku gilt er nicht über ihren Kindern: Eine Kind-View ohne eigenen Zeiger zeigt den der Anwendung. Den Zeiger der Anwendung setzt `BApplication::SetCursor()`. `HideCursor()` und `ShowCursor()` blenden ihn aus und wieder ein (gezählt, wie bei Haiku), und `ObscureCursor()` versteckt ihn, bis die Maus sich wieder bewegt, etwa während der Benutzer tippt.

**Zeiger beim Drag & Drop.** Zieht der Benutzer unter X11 etwas zu einem anderen Programm, zeigt der Zeiger, ob das Ziel die Daten annimmt („Kopieren“) oder nicht („Ablegen nicht möglich“). Diese beiden Zeiger kommen aus dem Zeigerthema des Desktops, über libXcursor, das erst zur Laufzeit geladen wird. Ohne Thema nimmt NewGUI die Zeiger der Zeigerschrift von X.

**Tests.** Die Headless-Plattform zeigt keinen Zeiger, merkt sich aber den zuletzt gesetzten. Ein Test kann so prüfen, welcher Zeiger über einer View erscheinen würde.

<sub>Entstanden in PRs #77–#81, #151–#153, #176, #180, #220, #223.</sub>

---

## 14. Betriebssysteme: die Plattformschicht

### 14.1 Eine Schicht zwischen Toolkit und Betriebssystem

Jedes Betriebssystem hat seine eigene Art, Fenster zu öffnen, Tastendrücke zu melden und die Zwischenablage zu verwalten. Damit nicht jedes Control das wissen muss, gibt es in NewGUI eine **Plattformschicht**. Sie übersetzt zwischen dem Toolkit und dem Fenstersystem: Ereignisse des Systems werden zu Nachrichten an die Fenster, und Wünsche der Fenster („öffne dich“, „zeige diesen Mauszeiger“) werden zu Aufrufen des Systems. Ein Programm wählt die Plattform beim Start mit `BApplication::UsePlatform()`. Ohne Angabe nimmt es die beste verfügbare.

### 14.2 SDL3: echte Fenster unter Linux, Windows und macOS

Die Plattform für den Alltag baut auf **SDL3** auf, einer verbreiteten Bibliothek für plattformübergreifende Fenster und Eingaben, die vor allem aus der Spieleentwicklung bekannt ist. Damit läuft NewGUI unter:

- **Linux** mit X11 und mit Wayland, den beiden Fenstersystemen der Linux-Desktops;
- **Windows**;
- **macOS** auf Apple-Silicon-Rechnern.

SDL liefert Fenster, Maus-, Tastatur- und Texteingabe, Input Methods, Bildschirminformationen mit Pixeldichte, Mauszeiger, die Zwischenablage und den OpenGL-Zugang für die Grafikkarte. Wo SDL nicht weit genug reicht, greift NewGUI direkt auf das jeweilige System zu: für Drag & Drop (Kapitel 15), Benachrichtigungen (Kapitel 16), Screenreader (Kapitel 17), die Menüleiste unter macOS (Kapitel 8), die Z-Order der Fenster, die Akzentfarbe und die Systemschriften.

**App-ID:** Unter Linux erkennt der Desktop die Fenster eines Programms an einer Kennung, der App-ID (unter Wayland `app_id`, unter X11 `WM_CLASS`). Heißt sie wie die `.desktop`-Datei des Programms, zeigt er die Fenster mit deren Namen und Symbol und ordnet sie dem Starter zu, den der Benutzer angeklickt hat. Ein Programm nennt sie mit `BApplication::SetAppMetadata("Beispiel", "1.0", "org.example.Beispiel")` am Anfang von `main()`, zusammen mit seinem Namen und seiner Version. NewGUI gibt sie an SDL weiter und schickt sie mit den Benachrichtigungen mit (ADR-119). Ohne sie nimmt SDL den Namen der ausführbaren Datei.

**Dateidialoge:** Zum Öffnen und Speichern von Dateien gibt es `BFilePanel`. Er zeigt den gewohnten Dialog des Betriebssystems, unter Windows und macOS den eigenen, unter Linux den des Desktops (über das sogenannte xdg-desktop-portal, unter GNOME also den GNOME-Dialog). Die gewählten Dateien kommen wie bei Haiku als Nachricht an die Anwendung. Auch Dateien, die der Benutzer im Dateimanager mit dem Programm öffnet oder auf das Programmsymbol zieht, erreichen die Anwendung so (`RefsReceived()`).

### 14.3 Headless: ohne Bildschirm

Die zweite Plattform heißt **headless** („ohne Kopf“) und braucht gar kein Fenstersystem. Fenster zeichnen in den Speicher auf einem **virtuellen Bildschirm**, dessen Größe und Pixeldichte sich einstellen lassen. Zwischenablage, Dateidialoge und Benachrichtigungen werden nachgebildet. Mit `NGUI_PLATFORM=headless` läuft jede NewGUI-Anwendung so.

Das ist vor allem für **automatische Tests** gedacht. Testserver haben keinen Bildschirm, und Tests sollen nicht davon abhängen, welcher Desktop gerade läuft. Auf der Headless-Plattform verhält sich eine Anwendung trotzdem genau wie auf einem echten Bildschirm, und ihre Fenster lassen sich als Bilder prüfen (Kapitel 21).

<sub>Entstanden in PRs #32, #33, #69, #73, #83, #84, #92, #120, #125–#130, #146, #147, #205.</sub>

---

## 15. Daten austauschen: Zwischenablage und Drag & Drop

### 15.1 Die Zwischenablage

Über die **Zwischenablage** (`BClipboard`) tauschen Programme Daten per Kopieren und Einfügen aus. Wie bei Haiku ist ihr Inhalt eine Nachricht, in der dieselben Daten in mehreren Formaten liegen können, jeweils unter dem Namen ihres MIME-Typs, etwa als einfacher Text und als formatierter Text. Das einfügende Programm nimmt das beste Format, das es versteht. Die Zwischenablage des Toolkits ist mit der des Betriebssystems verbunden.

### 15.2 Drag & Drop in der Anwendung

Beim **Drag & Drop** zieht der Benutzer etwas mit der Maus von einer Stelle zu einer anderen. In NewGUI ist das, wie bei Haiku, eine Nachricht, die man mit der Maus trägt. Eine View startet den Vorgang mit `DragMessage()`, meist wenn der Benutzer auf etwas drückt und die Maus bewegt. Unter dem Mauszeiger hängt ein Bild, entweder ein eigenes oder ein Ausschnitt der View. Views, über die der Zeiger fährt, erfahren davon und können zeigen, ob sie die Daten annehmen würden. Beim Loslassen bekommt die View unter dem Zeiger die Nachricht samt Ablageposition. Das funktioniert zwischen allen Fenstern einer Anwendung.

### 15.3 Drag & Drop mit anderen Programmen

Damit auch andere Programme die gezogenen Daten verstehen, legt man sie als MIME-Felder in die Nachricht, etwa Text als `text/plain` oder Dateien als Liste von Pfaden. NewGUI übersetzt sie in die Formate des jeweiligen Systems:

| System | Hineinziehen | Hinausziehen |
|---|---|---|
| **Windows** | Text, Dateien, Bilder und alle MIME-Typen (über OLE) | ja |
| **macOS** | Text, Dateien, Bilder und alle MIME-Typen (über NSPasteboard) | ja |
| **Linux mit X11** | alle angebotenen Typen (über das XDND-Protokoll) | ja; der Mauszeiger zeigt dabei, ob das Ziel annimmt, und große Datenmengen werden in Stücken übertragen |
| **Linux mit Wayland** | nur Dateien und Text | nein |

Die Einschränkung unter Wayland liegt an SDL: SDL belegt dort den einzigen Kanal für Drag & Drop und kennt nur Dateien und Text. Ein eigener zweiter Kanal würde unter GNOME die Zwischenablage stören. Das bleibt so, bis SDL mehr kann.

Textfelder und Listen nutzen das bereits: In einer `BTextView` lässt sich markierter Text ziehen, und eine `BListView` meldet, wenn ein Eintrag herausgezogen wird.

<sub>Entstanden in PRs #60, #82, #131, #132, #135–#137, #166, #168, #174, #175.</sub>

---

## 16. Benachrichtigungen

Programme können dem Benutzer eine **Benachrichtigung** des Systems zeigen: die kleinen Meldungen, die am Bildschirmrand erscheinen, etwa „Download abgeschlossen“. In NewGUI geht das wie bei Haiku über **`BNotification`**. Eine Benachrichtigung hat eine Art (Information, wichtig, Fehler oder Fortschritt), einen Titel, einen Text, ein Icon und, als Fortschrittsmeldung, einen Balken. Mit derselben Kennung ersetzt eine neue Benachrichtigung die alte; so lässt sich ein Fortschritt laufend aktualisieren. Klickt der Benutzer darauf, bekommt das Programm eine Nachricht. Ohne eigenes Icon zeigt sie Haikus Symbol für ihre Art.

| System | Wie |
|---|---|
| Linux | über den Benachrichtigungsdienst des Desktops (D-Bus) |
| Windows | als Hinweis eines Symbols im System-Tray der Taskleiste; Windows 10 und 11 zeigen ihn als Toast |
| macOS | über das Notification Center; macOS erlaubt das nur Programmen, die als App-Bundle verpackt sind |
| Headless | festgehalten, damit Tests sie prüfen und anklicken können |

<sub>Entstanden in PRs #139, #141, #142, #153.</sub>

---

## 17. Barrierefreiheit

### 17.1 Worum es geht

Blinde und sehbehinderte Menschen bedienen Computer mit einem **Screenreader**: einem Programm, das vorliest, was auf dem Bildschirm steht, und die Bedienung über die Tastatur oder eine Braillezeile ermöglicht. Dafür muss jedes Programm dem Screenreader mitteilen, was es zeigt: „Hier ist ein Button ‚Speichern‘, er hat den Fokus“, „Diese Checkbox ‚Automatisch speichern‘ ist angekreuzt“. Ein Toolkit, das das nicht kann, schließt diese Menschen aus.

### 17.2 Was NewGUI dafür tut

Jede View beschreibt sich selbst: ihre **Rolle** (Button, Checkbox, Liste …), ihren **Namen** (meist die Beschriftung), ihren **Wert**, ihre **Zustände** (angekreuzt, gesperrt, aufgeklappt …) und die **Aktionen**, die man auslösen kann. Aus diesen Angaben baut jedes Fenster einen Baum, den man sich auch als Text ausgeben lassen kann:

```
window "Einstellungen"
  group "Optionen"
    checkbox "Automatisch speichern" [focusable, checked] {click, focus}
    radiobutton "Klein" [focusable] {click, focus}
```

Darin stehen auch:

- die einzelnen **Einträge** von Listen, Bäumen, Tabs und offenen Menüs, obwohl sie technisch keine eigenen Views sind;
- **Tabellen** mit Kopfzeile, Zeilen und Zellen samt ihrer Position, sodass ein Screenreader „Zeile 3, Spalte Größe: 12 KB“ vorlesen kann;
- **Text** mit Zeichen-, Wort- und Zeilengrenzen, Text-Cursor und Markierung. Der Screenreader kann Text wort- oder zeilenweise lesen und die Markierung selbst setzen.

**Passwörter** erscheinen nie im Klartext.

Programme können außerdem **Ansagen** machen (`BWindow::Announce("Gespeichert")`), höflich, wenn der Benutzer pausiert, oder sofort. Eine View mit `SetLiveRegion()`, etwa eine Statuszeile, wird bei jeder Änderung automatisch angesagt. Controls ohne sichtbare Beschriftung, etwa ein Button mit nur einem Symbol, bekommen ihren Namen mit `SetAccessibleName()`.

### 17.3 Anbindung an die Screenreader des Systems

Den Baum reicht NewGUI über die Bibliothek **AccessKit** an das Betriebssystem weiter: unter Linux über AT-SPI (für Orca), unter Windows über UI Automation (für NVDA, JAWS, Sprachausgabe) und unter macOS über NSAccessibility (für VoiceOver). Screenreader können die Controls darüber auch bedienen, also klicken, Werte setzen und auf- und zuklappen. Unter Linux ist das gegen einen echten AT-SPI-Dienst geprüft.

Damit Barrierefreiheit nicht unbemerkt verloren geht, lässt sich der Baum in Tests mit einer Referenz vergleichen, und die automatische Layout-Prüfung warnt vor Controls ohne Namen (Kapitel 21).

<sub>Entstanden in PRs #108–#112, #115, #128.</sub>

---

## 18. Mehrsprachigkeit

### 18.1 Übersetzen

Ein Programm, das in mehreren Sprachen erscheinen soll, kennzeichnet jeden sichtbaren Text mit **`B_TRANSLATE()`**:

```cpp
auto button = std::make_unique<BButton>(B_TRANSLATE("Save"), …);
```

Zur Laufzeit ersetzt NewGUI den Text durch die Übersetzung in der Sprache des Benutzers. Die Übersetzungen liegen in **gettext-Katalogen**, dem verbreiteten Format freier Software. Es gibt dafür viele Werkzeuge und Übersetzungsplattformen. Die Texte sammelt das Standardwerkzeug `xgettext` aus dem Quellcode, Übersetzer bearbeiten sie in `.po`-Dateien, und daraus entstehen die `.mo`-Kataloge, die NewGUI liest. Auch **Pluralformen** werden unterstützt („1 Datei“, „2 Dateien“, in manchen Sprachen mit mehr als zwei Formen) sowie **Kontexte** für Wörter mit mehreren Bedeutungen. Die Sprache des Benutzers ermittelt NewGUI aus den Einstellungen des Systems.

Ein praktisches Hilfsmittel ist die **Pseudo-Lokalisierung** (`NGUI_LANGUAGE=x-pseudo`): Alle Texte erscheinen um etwa ein Drittel verlängert, mit Akzenten und in Klammern, aus „Save“ wird zum Beispiel „[Šávé~~]“. So sieht man ohne echte Übersetzung, wo das Layout für längere Sprachen zu eng ist und welche Texte vergessen wurden.

### 18.2 Zahlen, Daten und Uhrzeiten

Auch Zahlen und Daten schreibt man je nach Land verschieden: „1.234,5“ in Deutschland, „1,234.5“ in den USA; „30.11.2026“ oder „11/30/2026“. `BNumberFormat`, `BDateFormat` und `BTimeFormat` schreiben sie so, wie das Betriebssystem es für die Einstellung des Benutzers vorsieht.

<sub>Entstanden in PRs #90, #91.</sub>

---

## 19. Exportieren, Screenshots und Drucken

Weil alles, was NewGUI zeichnet, zuerst als DisplayList vorliegt (Kapitel 3), lässt sich dieselbe Zeichnung auf vielen Wegen ausgeben.

### 19.1 Screenshots

`BWindow::Snapshot()` und `BView::Snapshot()` zeichnen ein Fenster oder eine einzelne View neu in ein Bild, auf Wunsch nur einen Ausschnitt, in einer anderen Pixeldichte oder mit geöffneten Menüs. Das Ergebnis ist bitgenau das, was auf dem Bildschirm zu sehen ist. `EncodePng()` macht daraus eine PNG-Datei. Das ist nützlich für Dokumentation, Fehlerberichte und Tests.

### 19.2 SVG und PDF

- **SVG** ist das Vektorformat des Webs. `gfx::ExportSvg()` schreibt eine Zeichnung so, dass sie in jedem Browser verlustfrei skalierbar ist. Text wird wahlweise als Umriss oder als auswählbarer Text gespeichert.
- **PDF** ist das Format für Dokumente und Druck. `gfx::ExportPdf()` schreibt eine Seite, `gfx::PdfDocument` mehrseitige Dokumente. Text bleibt dabei durchsuchbar, die Schriften werden eingebettet. Eine PDF-Datei mit gleichem Inhalt ist immer byte-gleich, weil kein Erstellungsdatum hineingeschrieben wird.

`BWindow::Record()` und `BView::Record()` liefern die Zeichnung eines Fensters oder einer View für einen solchen Export.

### 19.3 Drucken

Gedruckt wird wie bei Haiku mit **`BPrintJob`**:

1. `ConfigPage()` zeigt einen Dialog für Papierformat, Ausrichtung und Maßstab.
2. `ConfigJob()` zeigt den Druckdialog mit Druckerauswahl, Kopien und Seitenbereich.
3. Das Programm zeichnet seine Seiten mit `DrawView()`, schließt jede mit `SpoolPage()` ab und schickt den Auftrag mit `CommitJob()`.

Ausgegeben wird als **PDF-Datei**, unter Linux und macOS über **CUPS**, das übliche Drucksystem dort, und unter Windows über dessen Druckschnittstelle. Während des Druckens sagt `IsPrinting()` einer View, dass sie Dinge weglassen soll, die nur auf den Bildschirm gehören, etwa den Fokusrahmen.

<sub>Entstanden in PRs #94, #100, #121, #122, #124, #216.</sub>

---

## 20. Automatisieren: Scripting, Fernsteuerung, Aufzeichnung

### 20.1 Was „Scripting“ hier bedeutet

NewGUI enthält **keine eingebaute Skriptsprache** wie Lua oder Python. Gemeint ist Haikus **Scripting-Protokoll**: Jede laufende Anwendung lässt sich über Nachrichten abfragen und fernbedienen, als hätte sie eingebaute Automatisierungsschnittstellen. Man kann fragen „Welchen Wert hat der Slider ‚Lautstärke‘ im Fenster ‚Einstellungen‘?“ oder anordnen „Setze ihn auf 30“, ohne dass das Programm dafür eigenen Code enthält.

### 20.2 Wie eine Anfrage aussieht

Eine Scripting-Nachricht enthält einen **Befehl** (abfragen, setzen, zählen, erzeugen, löschen, ausführen) und eine Kette von **Specifiern**, die den Weg zum Ziel beschreibt, wie eine Adresse: *Eigenschaft „Value“ der View „slider“ des Fensters „Einstellungen“*. Die Anwendung reicht die Nachricht Schritt für Schritt weiter, an das Fenster, dann an die View, und schickt eine Antwort mit dem Ergebnis zurück.

Alle Standardklassen kennen Haikus Standardeigenschaften: Anwendungen ihre Fenster, Fenster ihren Titel, ihre Größe und ihre Views, Controls ihren Wert, ihre Beschriftung und ihre Freigabe, Textfelder ihren Text, Listen ihre Auswahl. Eigene Klassen fügen eigene Eigenschaften hinzu.

### 20.3 Fernsteuerung aus einem anderen Programm

Auf ausdrücklichen Wunsch (`BApplication::EnableRemoteControl()` oder `NGUI_REMOTE_CONTROL=1`) nimmt eine Anwendung solche Nachrichten auch von anderen Programmen desselben Benutzers an, über einen lokalen Socket. Zur Sicherheit muss sich jede Verbindung mit einem zufälligen Schlüssel ausweisen, den nur der Benutzer lesen kann. Ohne Freigabe ist die Fernsteuerung ganz aus.

Dazu gibt es das Kommandozeilenwerkzeug **`ngui-hey`**, nach Haikus Werkzeug `hey`:

```
$ ngui-hey -l                                                   # welche Programme erlauben es?
$ ngui-hey meinprogramm get Title of Window 0                   # Titel des ersten Fensters
$ ngui-hey meinprogramm set Value of View slider of Window Einstellungen to 30
```

So lassen sich Programme aus Shell-Skripten steuern, etwa für automatische Abläufe, Vorführungen oder Tests von außen.

### 20.4 Eingaben aufzeichnen und wiedergeben

Ein Fehler, der nur beim Benutzer auftritt, ist schwer nachzustellen. NewGUI kann deshalb alle Eingaben eines Benutzers **aufzeichnen**: jede Mausbewegung, jeden Klick, jeden Tastendruck, mit genauen Zeitpunkten. Das geschieht nur, wenn der Benutzer zugestimmt hat (`BApplication::StartRecording()`) oder das Programm ausdrücklich mit `NGUI_RECORD=datei` gestartet wurde. Eingaben in Passwortfelder und in Views, die das Programm als privat markiert, stehen nur unkenntlich in der Datei.

Der Entwickler spielt die Aufzeichnung später in einem automatischen Test wieder ab (`Driver::Replay()`, Kapitel 21), ohne Bildschirm und mit einer virtuellen Clock. Aus dem Fehlerbericht wird so ein Test, der beweist, dass der Fehler behoben ist und nicht wiederkommt. `ngui-replay --dump` zeigt den Inhalt einer Aufzeichnung lesbar an.

<sub>Entstanden in PRs #102–#107, #164, #216.</sub>

---

## 21. Anwendungen testen

### 21.1 Das Problem

Oberflächen automatisch zu testen, ist bekanntermaßen mühsam. Tests brauchen einen Bildschirm, hängen von Schriften und Desktop ab, müssen mit festen Pausen auf Animationen warten und schlagen trotzdem manchmal zufällig fehl. NewGUI bringt deshalb ein **Test-Kit** mit, das nicht nur das Toolkit selbst testet, sondern ausdrücklich für Anwendungen gedacht ist, die mit NewGUI gebaut werden.

### 21.2 Der Test-Driver

Ein Test startet die Anwendung auf der Headless-Plattform (Abschnitt 14.3) und steuert sie mit einem **Driver**:

```cpp
TestEnvironment environment;            // stehende Clock, Englisch, helle Farben
MyApplication app;
Driver driver(app);                     // die Anwendung läuft in ihrem eigenen Thread

WindowRef window = driver.Window("Anmeldung");
ASSERT_TRUE(driver.Type(window.Find<BTextControl>("name"), "Anna"));
ASSERT_TRUE(driver.Click(window.Find<BButton>("ok")));
ASSERT_TRUE(driver.WaitForIdle());
EXPECT_EQ(window.Find("status").Text(), "Willkommen, Anna");
```

- **Finden:** Fenster nach Titel, Views nach Name, Beschriftung oder Pfad im View-Baum.
- **Bedienen:** Klicken, Tippen, Tasten drücken, Ziehen und Scrollen. Diese Eingaben gehen denselben Weg wie echte, die Anwendung merkt keinen Unterschied.
- **Warten ohne Raten:** `WaitForIdle()` wartet genau so lange, bis die Anwendung mit allem fertig ist: keine Nachricht mehr unterwegs, kein Fenster beschäftigt, kein Timer fällig. Feste Pausen sind nicht nötig. Hängt etwas, sagt der Fehlerbericht, welches Fenster woran arbeitet.
- **Stehende Clock:** Weil die Zeit im Test steht, verhalten sich Tooltips, Blinken und Wiederholungen jedes Mal gleich. Der Test stellt die Clock gezielt weiter.

### 21.3 Vergleiche mit Referenzen (Snapshots)

Ein **Snapshot-Test** vergleicht ein Ergebnis mit einer gespeicherten Referenz:

- **Bilder:** `EXPECT_IMAGE_SNAPSHOT(window, "Anmeldung")` vergleicht das Fenster mit einem Referenzbild. Kleine Abweichungen durch Antialiasing lassen sich tolerieren. Bei einem Unterschied entsteht ein Differenzbild und ein Bericht im Browser.
- **Aufbau:** `EXPECT_LAYOUT_SNAPSHOT` vergleicht den View-Baum mit Positionen als Text. Solche Tests sind unempfindlich gegenüber Pixelunterschieden.
- **Barrierefreiheit:** `EXPECT_ACCESSIBILITY_SNAPSHOT` vergleicht, was ein Screenreader sehen würde.
- **Vektorausgabe:** `EXPECT_SVG_SNAPSHOT` vergleicht einen SVG-Export.

Ändert sich das Aussehen absichtlich, erneuert man die Referenzen mit `NGUI_UPDATE_SNAPSHOTS`.

### 21.4 Automatische Layout-Prüfung

Das **Layout-Lint** sucht in einem Fenster nach typischen Fehlern:

- Views, die sich überlappen;
- Texte, die abgeschnitten sind;
- Views, die zu klein für ihren Inhalt sind oder aus ihrem Elternelement herausragen;
- eine Tab-Reihenfolge, die nicht der Lesereihenfolge folgt;
- Controls ohne Namen für Screenreader.

`LintMatrix()` wiederholt diese Prüfung automatisch unter erschwerten Bedingungen: in mehreren Pixeldichten, mit Pseudo-Lokalisierung, mit größerer Schrift und in allen Looks. So fällt ein Layout, das nur auf Englisch passt, schon im Test auf.

<sub>Entstanden in PRs #25, #92–#95, #97.</sub>

---

## 22. Leistung

Eine Oberfläche muss sich flüssig anfühlen. NewGUI misst deshalb regelmäßig, was ein Bild kostet: das Aufzeichnen, das Rastern mit Skia und Blend2D und das Anzeigen, für typische Fenster von 640 × 480 bis 3840 × 2160 Pixeln (4K). Die Messungen laufen mit **Google Benchmark** bei jeder Änderung, die Ergebnisse stehen auf der Doku-Site unter „Leistung des CPU-Pfads“.

Die wichtigste Optimierung daraus: Ein Fenster zeichnet und rastert nur die Bereiche neu, die sich geändert haben (Abschnitt 3.6). Den Rest behält es aus dem vorigen Bild. Blinkt der Text-Cursor in einem großen Fenster, kostet das nur einen winzigen Bruchteil eines ganzen Bildes. Für große Fenster auf hochauflösenden Bildschirmen steht zusätzlich die Grafikkarte zur Verfügung (Abschnitt 3.4).

<sub>Entstanden in PRs #158, #159, #162.</sub>

---

## 23. Wie das Projekt Qualität und Sicherheit prüft

Eine UI-Bibliothek steckt später in vielen Programmen. Fehler und Sicherheitslücken darin treffen alle. Das Projekt prüft sich deshalb bei jeder Änderung auf mehreren Wegen. Alles läuft automatisch auf GitHub.

- **Tests:** Rund 740 automatische Tests prüfen Kern, Renderer, Plattformen, Text, Looks, Druck und Test-Kit. Für jeden Look gibt es Referenzbilder. Eine Seite der Dokumentation führt jeden Test des letzten Laufs mit Begründung auf (**Test-Nachweis**), und ein **Coverage-Bericht** zeigt, welche Zeilen des Codes die Tests durchlaufen.
- **Viele Compiler und Systeme:** Jede Änderung wird mit GCC 13 und 14, Clang 19 und 20, Microsofts Compiler (MSVC 2022) und Apples Clang gebaut, unter Linux, Windows und macOS. Warnungen gelten als Fehler. Ein Gesamtergebnis („Build“) muss grün sein, bevor eine Änderung auf den `main`-Branch darf.
- **Speicherfehler finden:** Zusätzliche Läufe mit sogenannten Sanitizern und mit Valgrind spüren Speicherfehler auf, etwa Zugriffe außerhalb eines Puffers oder das Lesen nicht initialisierter Werte.
- **Fuzzing:** Ein Fuzzer füttert Programmteile mit Millionen zufällig veränderter Eingaben und schaut, ob etwas abstürzt. Das findet Fehler, an die kein Mensch beim Schreiben von Tests denkt. NewGUI hat 38 solcher Fuzz-Ziele: für alles, was Daten von außen liest (Bilder, Schriften, Übersetzungskataloge, Nachrichten, Aufzeichnungen, Fernsteuerung), aber auch für Layout, Listen und Menüs. Sie laufen jede Nacht. Gefundene Fehlerfälle werden dauerhaft als Tests aufbewahrt.
- **Statische Analyse:** GitHubs **CodeQL** sucht im Quelltext nach typischen Sicherheitsmustern. Die **OpenSSF Scorecard** bewertet, wie gut das Projekt gängige Sicherheitspraktiken einhält.
- **Abhängigkeiten überwachen:** Eine **SBOM** (Software Bill of Materials), also eine Liste aller mitgelieferten Fremdbibliotheken, wird bei jeder Änderung und zusätzlich wöchentlich mit der Schwachstellendatenbank **OSV** abgeglichen. Bekannte Lücken fallen so auf, auch wenn sich am eigenen Code nichts geändert hat. **Dependabot** schlägt Aktualisierungen automatisch vor.
- **Reproduzierbare Builds:** Wer den Quellcode baut, soll bitgenau dasselbe Ergebnis erhalten wie das Projekt. Damit lässt sich nachprüfen, dass eine veröffentlichte Datei wirklich aus dem veröffentlichten Quellcode stammt. Die Bibliothek wird dazu an zwei Orten gebaut, und die Prüfsummen müssen übereinstimmen.
- **Nachweisbare Herkunft:** Veröffentlichte Versionen tragen eine signierte **SLSA-Provenance**. Das ist ein fälschungssicherer Nachweis, welcher Build aus welchem Quellcode die Dateien erzeugt hat.
- **Dokumentation:** Eine Website (<https://dirkjink.github.io/NewGUI/>) enthält die Projektdokumente, den Test-Nachweis, den Coverage-Bericht, die Leistungsmessungen und eine aus dem Code erzeugte API-Referenz. Alles außer den Dokumenten selbst wird bei jedem Lauf neu erzeugt; keine Zahl ist von Hand eingetragen.

<sub>Entstanden in PRs #2–#9, #19, #21, #34, #71, #125, #130, #133, #134, #138, #140, #187, #189.</sub>

---

## 24. Bauen, Abhängigkeiten und Einstellungen

### 24.1 Bauen

NewGUI wird mit **CMake** gebaut, dem verbreitetsten Build-System für C++. Die Fremdbibliotheken besorgt der Paketmanager **vcpkg** automatisch beim ersten Konfigurieren, in genau festgelegten Versionen. Gebraucht werden CMake 3.27 oder neuer, Ninja, ein C++23-Compiler (GCC 13+, Clang 19+, MSVC 2022 oder Apples Clang) und vcpkg.

Für die üblichen Zwecke gibt es fertige **Presets**:

| Preset | Zweck |
|---|---|
| `debug`, `release` | Entwicklung bzw. optimierter Build |
| `ci` | wie in der automatischen Prüfung, Warnungen gelten als Fehler |
| `skia` | mit Skia, SDL3, Blend2D und Screenreader-Anbindung, dazu die Demo-Anwendung |
| `docs` | mit Coverage-Messung und API-Referenz |
| `fuzz` | Fuzzing-Programme (braucht Clang) |
| `bench` | Leistungsmessungen |

```sh
cmake --workflow --preset skia                # bauen und testen
build/skia/ngui_demo/ngui-demo                # die Demo starten
```

Die **Demo** zeigt die meisten Funktionen auf mehreren Tabs: Controls, Listen, eine Dateitabelle, Icons, Farben, die Looks zum Umschalten und Benachrichtigungen. Sie hat eine deutsche Übersetzung.

### 24.2 Abhängigkeiten

NewGUI ist in mehrere Bibliotheken aufgeteilt, damit ein Programm nur mitnimmt, was es braucht. Der Kern hat keine einzige Fremdabhängigkeit. Alles Weitere schaltet man über **Features** von vcpkg zu, die jeweils eine Teilbibliothek mit ihren Abhängigkeiten bauen:

| Feature | Teilbibliothek | Wofür |
|---|---|---|
| – | `ngui` | der Kern: Canvas-Schicht, Nachrichten, Fenster, Views, Controls, Layout, Looks, Headless-Plattform |
| `text` | `ngui_text` | Text mit HarfBuzz, libunibreak, SheenBidi und den mitgelieferten Schriften |
| `svg` | `ngui_svg` | Vektor-Icons mit lunasvg |
| `skia` | `ngui_skia` | der Renderer Skia, PDF-Export und Drucken |
| `blend2d` | `ngui_blend2d` | der zweite Renderer |
| `sdl3` | `ngui_sdl3` | echte Fenster unter Linux, Windows und macOS |
| `accessibility` | in `ngui_sdl3` | Anbindung an Screenreader über AccessKit |
| `tests` | `ngui::testkit` | Tests und Test-Kit |
| `bench` | `ngui_bench` | Leistungsmessungen |

Ein Programm mit echten Fenstern braucht also mindestens `text`, `svg`, `skia` und `sdl3`.

#### Baum der direkten und transitiven Abhängigkeiten

Der Kern `ngui` hat keine Abhängigkeiten (`"dependencies": []` in `vcpkg.json`). Alles andere kommt über die vcpkg-Features. Der Baum zeigt die **direkten** Abhängigkeiten je Feature auf der ersten Ebene und die **transitiven** darunter, jeweils mit Version und Lizenz. Ermittelt wurde er mit `vcpkg depend-info` gegen die Baseline `277978ad`, für alle Features und das Triplet x64-linux.

```
newgui 0.1.0
│
├── [tests]
│   ├── gtest 1.18.0                         (BSD-3-Clause)
│   └── libpng 1.6.59#1                      (libpng-2.0)
│       └── zlib 1.4                         (Zlib)
│
├── [text]
│   ├── harfbuzz 15.1.0#1  (ohne Default-Features)   (MIT)
│   ├── libunibreak 7.0#1  (Overlay-Port)    (zlib-acknowledgement)
│   └── sheenbidi 3.0.0                      (Apache-2.0)
│
├── [svg]
│   └── lunasvg 3.5.0#1  (Overlay-Port)      (MIT)
│       └── plutovg 1.3.3#1  (Overlay-Port)  (MIT)
│
├── [skia]
│   ├── skia[png, freetype, gl, pdf] 148#1   (BSD-3-Clause)
│   │   ├── abseil 20260107.1#3              (Apache-2.0)
│   │   ├── expat 2.10.0                     (CC0-1.0 AND MIT)
│   │   ├── freetype 2.15.0                  (FTL OR GPL-2.0+)
│   │   ├── libpng 1.6.59#1                  (libpng-2.0)
│   │   │   └── zlib 1.4                     (Zlib)
│   │   ├── opengl-registry 2026-08-03       (Khronos-Header)
│   │   │   └── egl-registry 2026-11-06      (Apache-2.0)
│   │   └── zlib 1.4                         (Zlib)
│   └── freetype 2.15.0  (direkt, ohne Default-Features)
│
├── [sdl3]
│   ├── sdl3[x11, wayland, dbus] 3.4.20      (Apache-2.0/BSD-3/MIT/Zlib)
│   │   └── dbus 1.16.4                      (AFL-2.1 OR GPL-2.0+)
│   │       └── expat 2.10.0                 (CC0-1.0 AND MIT)
│   └── dbus 1.16.4  (direkt, ohne systemd; nur Linux)
│
├── [blend2d]
│   └── blend2d[jit] 2025-03-08#1            (Zlib)
│       └── asmjit 2025-10-13                (Zlib)
│
├── [accessibility]
│   └── accesskit-c 0.23.2#1  (Overlay-Port, vorgebaut)   (MIT OR Apache-2.0)
│
└── [bench]
    ├── benchmark 1.10.0                     (Apache-2.0)
    └── libpng 1.6.59#1 → zlib 1.4
```

**Nur Build-Werkzeuge.** Diese Pakete laufen nur beim Bauen. Sie werden nicht gelinkt und gehören nicht zur ausgelieferten Bibliothek:

```
vcpkg-cmake, vcpkg-cmake-config            ← fast alle Ports
vcpkg-tool-meson → vcpkg-cmake-get-vars    ← harfbuzz
skia: vcpkg-gn → vcpkg-tool-gn
      vcpkg-pkgconfig-get-modules → pkgconf → vcpkg-tool-meson
      vcpkg-cmake-get-vars → vcpkg-cmake
```

**Abweichungen je Plattform:**

- **Windows (x64-windows):** skia bringt zusätzlich `dlfcn-win32` und `opengl` mit. `sdl3` hat dort keine Abhängigkeiten, `dbus` fällt weg.
- **macOS (arm64-osx):** wie Linux, aber ohne `dbus`. `sdl3` hat keine Abhängigkeiten.

**Zur Laufzeit geladen, nicht über vcpkg:** Einige Bibliotheken des Systems werden erst zur Laufzeit per `dlopen` geladen. Zum Bauen sind sie nicht nötig:

- fontconfig für Systemschriften unter Linux
- libdbus, das SDL für das Portal lädt und NewGUI selbst für die Benachrichtigungen und die Akzentfarbe
- CUPS für das Drucken
- libX11 für Drag & Drop unter X11 (XDND)
- libXcursor für die Drag-Mauszeiger unter X11

Unter Windows kommen DirectWrite, OLE, GDI und `Shell_NotifyIcon` aus dem System, unter macOS CoreText und AppKit.

#### Versionen, Release-Daten und Lizenzen

Stand ist die vcpkg-Baseline `277978ad`. Als Release-Datum gilt das Datum des GitHub- bzw. GitLab-Releases. Wo es keines gibt, steht das Datum des Commits, den der Port baut (markiert mit ¹).

**Direkte Abhängigkeiten**

| Paket | Feature | Beitrag | Version | Release-Datum | Lizenz | URL |
|---|---|---|---|---|---|---|
| accesskit-c | accessibility | Bindet Screenreader an (in `ngui_sdl3`): Der Barrierefreiheitsbaum geht über AT-SPI (Linux), UI Automation (Windows) und NSAccessibility (macOS) ans Betriebssystem, und Screenreader können die Controls bedienen. Ohne das Feature bleibt das Modell mit Snapshots und Lint, nur ohne Verbindung zum System. | 0.23.2 (Port #1, Overlay) | 2026-11-01 | MIT OR Apache-2.0 | <https://github.com/AccessKit/accesskit-c> |
| benchmark | bench | Google Benchmark für `ngui_bench`: misst die Frame-Kosten des CPU-Pfads je Fenstergröße und Skalierung, das Rastern mit Skia und Blend2D und den Clip-Fan-out. Die Werte stehen auf der Doku-Site. | 1.10.0 | 2026-10-14 | Apache-2.0 | <https://github.com/google/benchmark> |
| blend2d [jit] | blend2d | Das zweite, unabhängige Backend (`ngui_blend2d`). Es belegt die Austauschbarkeit der Canvas-Schicht (C1×: achsparallele Primitive pixelgleich zu Skia) und lässt sich mit `NGUI_BACKEND=blend2d` wählen; die JIT-Pipelines laufen über AsmJit. | 2025-03-08 (Port #1) | 2025-03-08 ¹ | Zlib | <https://github.com/blend2d/blend2d> |
| dbus | sdl3 (nur Linux) | Nur die Header; libdbus wird zur Laufzeit per `dlopen` geladen. SDL braucht sie für das Portal (Dateidialoge, Farbschema), NewGUI für Benachrichtigungen (`org.freedesktop.Notifications`) und die Akzentfarbe. Der direkte Eintrag schaltet systemd ab. | 1.16.4 | 2026-11-12 | AFL-2.1 OR GPL-2.0-or-later | <https://gitlab.freedesktop.org/dbus/dbus> |
| freetype | skia | Rastert in Skia die Glyphen der Typefaces, die aus den Schriftdateien des Text-Subsystems entstehen. Der direkte Eintrag schaltet nur die Standard-Features (brotli, bzip2) ab; NewGUI ruft FreeType nicht selbst auf. | 2.15.0 | 2026-10-11 | FTL OR GPL-2.0-or-later | <https://www.freetype.org/> |
| gtest | tests | Testframework der rund 740 Tests und Grundlage der Makros des Test-Kits (`EXPECT_IMAGE_SNAPSHOT`, `EXPECT_LAYOUT_SNAPSHOT`, `EXPECT_SVG_SNAPSHOT`, `EXPECT_ACCESSIBILITY_SNAPSHOT`). | 1.18.0 | 2026-08-10 | BSD-3-Clause | <https://github.com/google/googletest> |
| harfbuzz | text | Formt Text zu Glyph-Runs, mit Kerning und Ligaturen, und liefert die Schriftmetriken: Höhe, BoundingBox, Unicode-Abdeckung für `BFont::Blocks()`, Spacing, False Bold. Grundlage von `BFont`, `TextLayout`, `BTextView` und allen Beschriftungen; ohne FreeType oder ICU. | 15.1.0 (Port #1) | 2026-11-04 | MIT AND MIT-Modern-Variant | <https://github.com/harfbuzz/harfbuzz> |
| libpng | tests, bench | Liest und schreibt PNG im Test-Kit (`DecodePng`/`EncodePng`): Referenzbilder der Snapshots, Differenzbilder, HTML-Bericht. Grenzen für Seitenlänge und Pixelzahl schützen vor manipulierten Headern. | 1.6.59 (Port #1) | 2026-09-28 ¹ | libpng-2.0 | <https://github.com/pnggroup/libpng> |
| libunibreak | text | Liefert die Unicode-Grenzen: UAX #14 für Zeilen, UAX #29 für Grapheme und Wörter. Darauf beruhen Umbruch, Cursorbewegung je Graphem, Wortauswahl, Fallback-Schriften je Cluster und die Wortgrenzen für Screenreader. | 7.0 (Port #1, Overlay) | 2026-04-10 | zlib-acknowledgement | <https://github.com/adah1972/libunibreak> |
| lunasvg | svg | Rendert SVG-Icons in ein `BBitmap` (`ngui_svg`): Haikus 708 Icons, die Typsymbole von `BAlert`, die Icons der Benachrichtigungen, `BIconUtils`. Das Level of Detail kommt als CSS-Media-Queries; das Rendern ist unabhängig vom Backend. | 3.5.0 (Port #1, Overlay) | 2025-09-14 | MIT | <https://github.com/sammycage/lunasvg> |
| sdl3 [x11, wayland, dbus] | sdl3 | Die Plattformschicht für echte Fenster unter Linux (X11, Wayland), Windows und macOS (`ngui_sdl3`). SDL liefert Ereignisse, IME, Hoch-DPI, Bildschirme, Cursor, Zwischenablage, den OpenGL-Kontext für die GPU, transparente Fenster mit Hit-Test, Hell/Dunkel, Dateidialoge und Drops. NewGUI hängt sich zusätzlich an SDLs native Fenster: OLE, NSPasteboard und XDND für Drag & Drop, die macOS-Menüleiste, `SendBehind()`. | 3.4.20 | 2026-11-03 | Apache-2.0 AND BSD-3-Clause AND MIT AND Zlib | <https://www.libsdl.org> |
| sheenbidi | text | Bidirektionaler Text (UAX #9): gemischtes Arabisch, Hebräisch und Latein in visueller Reihenfolge, mit automatischer Absatzrichtung; Cursor, Klicks und Auswahl folgen dem Bildschirm. | 3.0.0 | 2026-01-24 | Apache-2.0 | <https://github.com/Tehreer/SheenBidi> |
| skia [png, freetype, gl, pdf] | skia | Das Ziel-Backend (`ngui_skia`). Rastert auf der CPU und über OpenGL (`gl`), auch linear und nur in geänderten Bereichen. `pdf` liefert `ExportPdf()`, `PdfDocument` und `SkiaPrintService` (PDF, CUPS, GDI), `png` liefert `EncodePng()` für Screenshots. Schriften kommen als Dateien aus dem Text-Subsystem, nicht vom System. | 148 (Port #1, Milestone m148) | 2026-04-14 ¹ | BSD-3-Clause | <https://skia.org> |

**Transitive Abhängigkeiten (gelinkt bzw. Header)**

| Paket | Kommt über | Version | Release-Datum | Lizenz | URL |
|---|---|---|---|---|---|
| abseil | skia | 20260107.1 (Port #3) | 2026-02-11 | Apache-2.0 | <https://github.com/abseil/abseil-cpp> |
| asmjit | blend2d | 2025-10-13 | 2025-05-08 ¹ ² | Zlib | <https://asmjit.com/> |
| egl-registry | skia → opengl-registry | 2026-11-06 | 2026-11-06 ¹ | Apache-2.0 | <https://github.com/KhronosGroup/EGL-Registry> |
| expat | skia, dbus | 2.10.0 | 2026-11-02 | CC0-1.0 AND MIT | <https://github.com/libexpat/libexpat> |
| opengl-registry | skia | 2026-08-03 | 2026-08-03 ¹ | MIT ³ | <https://github.com/KhronosGroup/OpenGL-Registry> |
| plutovg | lunasvg | 1.3.3 (Port #1, Overlay) | 2026-05-18 | MIT | <https://github.com/sammycage/plutovg> |
| zlib | libpng, skia | 1.4 | 2026-11-05 | Zlib | <https://www.zlib.net/> |

Nur unter Windows kommen über skia noch `dlfcn-win32` und `opengl` hinzu.

**Nur Build-Werkzeuge (nicht gelinkt)**

| Paket | Version | Release-Datum | Lizenz | URL |
|---|---|---|---|---|
| pkgconf | 3.0.3 (Port #1) | 2026-07-14 | ISC-artig ³ | <https://github.com/pkgconf/pkgconf> |
| vcpkg-tool-meson (Meson) | 1.12.1 (Port #2) | 2026-09-22 | Apache-2.0 AND MIT | <https://github.com/mesonbuild/meson> |
| vcpkg-tool-gn (GN) | 2025-08-05 (Port #1) | 2025-08-05 ¹ | BSD-3-Clause ⁴ | <https://gn.googlesource.com/gn/> |
| vcpkg-cmake | 2026-11-09 | 2026-11-09 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-cmake> |
| vcpkg-cmake-config | 2026-07-21 | 2026-07-21 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-cmake-config> |
| vcpkg-cmake-get-vars | 2025-05-29 | 2025-05-29 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-cmake-get-vars> |
| vcpkg-gn | 2025-08-05 | 2025-08-05 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-gn> |
| vcpkg-pkgconfig-get-modules | 2024-04-03 | 2024-04-03 ⁵ | MIT | <https://github.com/microsoft/vcpkg/tree/master/ports/vcpkg-pkgconfig-get-modules> |

**Anmerkungen**

1. **Kein Release:** Der Port baut einen bestimmten Commit oder ein Tag ohne Release. Das Datum ist das des Commits; bei GN ist es das der CIPD-Version.
2. **asmjit:** vcpkg führt die Version als 2025-10-13, der gebaute Commit `9eb6edb` ist aber vom 2025-05-08.
3. **Lizenz nicht im Port-Manifest:** Bei opengl-registry und pkgconf hat vcpkg keine Lizenz eingetragen; sie ist aus den Quellen ermittelt.
   - opengl-registry: Die installierten Header (`glext.h`, `gl3.h`) tragen `SPDX-License-Identifier: MIT`.
   - pkgconf: `COPYING` ist eine ISC-artige Erlaubnis.
4. **GN:** die Upstream-Lizenz von Chromium, nicht im Port geprüft.
5. **Hilfsports von vcpkg:** Sie gehören zum vcpkg-Repository; ihre Version ist ein Datum.

**Lizenzhinweise:**

- **dbus und freetype** sind doppelt lizenziert und werden unter der freien Alternative genutzt: AFL-2.1 bzw. FTL.
- **dbus** wird nur für die Header gebraucht. SDL lädt die libdbus des Systems zur Laufzeit.
- **FTL** verlangt eine Nennung in der Dokumentation.

Den Baum für den aktuellen Stand erzeugt:

```sh
vcpkg depend-info --x-feature=tests --x-feature=text --x-feature=svg --x-feature=skia \
  --x-feature=sdl3 --x-feature=blend2d --x-feature=accessibility --x-feature=bench --format=tree
```

#### Funktionale Überschneidungen

Jede Bibliothek ist für sich vollständig. Deshalb bringen manche Fähigkeiten mit, die eine andere ebenfalls hat. Ein Teil dieser Überschneidungen ist gewollt, ein Teil ist Ballast, und die teuersten hat das Projekt beim Einrichten der Pakete bewusst ausgeschlossen. Grundlage dieser Übersicht sind die Paketbeschreibungen der Baseline, die Quellen von lunasvg und plutovg sowie die Upstream-Quellen von Blend2D und AccessKit.

**Zur Laufzeit doppelt vorhanden**

| Funktion | Wer sie mitbringt | Bewertung |
|---|---|---|
| **D-Bus-Client** (Linux) | Die **libdbus** des Systems: SDL und NewGUI laden sie per `dlopen` für Portal, Benachrichtigungen und Akzentfarbe. Dazu **zbus**, eine eigene D-Bus-Implementierung in Rust mit eigenem Async-Executor, fest eingebaut in die statische AccessKit-Bibliothek | Echte Doppelung: Mit Barrierefreiheit hält ein Programm zwei unabhängige D-Bus-Stacks und zwei Verbindungen zum Session-Bus. Vermeiden lässt sich das nicht, weil AccessKit vorgebaut kommt |
| **Vektor-Rasterer** | **Skia**, **Blend2D** und **plutovg**, mit dem lunasvg die Icons zeichnet (ein von FreeType abgeleiteter Scanline-Rasterer mit eigenem Stroker) | Gewollt: Icons sehen dadurch unabhängig vom Backend gleich aus und werden immer linear geblendet (Kapitel 12). Der Preis ist ein dritter Rasterer |
| **Schriftdateien lesen und Glyphen rastern** | **HarfBuzz** (Metriken, Umrisse für den SVG-Export), **FreeType** (in Skia), die eigene Font-Engine von **Blend2D**, **stb_truetype** in plutovg (für Text in SVG-Dateien) | Je Backend unvermeidbar. stb_truetype ist Ballast, denn Haikus Icons enthalten keinen Text |
| **PNG schreiben** | **libpng** (Test-Kit und Skias `EncodePng()`, dieselbe Bibliothek), der **eigene PNG-Codec von Blend2D** (`EncodePng()` des Blend2D-Backends), **stb_image_write** in plutovg, der **eigene PNG-Lader und -Speicherer von SDL 3.4** | Genutzt werden nur libpng und der Codec von Blend2D; die übrigen sind eingebaut, aber unbenutzt |
| **Deflate/Inflate** (Kompression) | **zlib** (für libpng und die PDF-Kompression von Skia), die **eigene Deflate-Implementierung von Blend2D**, **stb_image** in plutovg | Folge der mehrfachen PNG-Implementierungen |

**Gebaut oder gelinkt, aber kaum oder gar nicht gebraucht**

| Paket | Warum es da ist | Nutzen für NewGUI |
|---|---|---|
| **expat** | eine Pflichtabhängigkeit von Skia im vcpkg-Port (Skias XML-Parser) und von libdbus | Keiner erkennbar: NewGUI nutzt keine Skia-Funktion, die XML liest, und libdbus wird nur wegen ihrer Header gebaut. lunasvg hat einen eigenen XML-Parser. Trotzdem steht expat in der SBOM, und seine Schwachstellen mussten bewertet werden (PRs #138, #140) |
| **dbus** (vcpkg-Paket) | SDLs Feature `dbus` und NewGUIs eigener D-Bus-Code brauchen die Header | vcpkg baut die ganze libdbus mitsamt expat, gelinkt wird sie nie. Zur Laufzeit kommt die libdbus des Systems |
| **abseil** | eine Pflichtabhängigkeit von Skia 148 | NewGUI nutzt abseil nicht direkt |
| **opengl-registry**, **egl-registry** | Skias Feature `gl` | nur Header; für den GPU-Pfad nötig |

**Bewusst vermieden**

Ohne diese Entscheidungen gäbe es deutlich mehr Doppelungen:

- **Skia ohne HarfBuzz, ICU und fontconfig:** Formen, Unicode und das Finden von Schriften erledigt allein das Text-Subsystem. Sonst gäbe es zwei Wege zum Shaping und zwei Arten, Schriften zu finden.
- **Pakete ohne Standard-Features:** FreeType ohne brotli und bzip2, dbus ohne systemd, SDL3 ohne Audio und Joysticks.
- **Eigene kleine Implementierungen statt großer Bibliotheken:** ein eigener Leser für `.mo`-Kataloge statt gettext, Zahlen- und Datumsformate über die C-Bibliothek bzw. Windows statt ICU, fontconfig zur Laufzeit geladen mit selbst deklarierten Funktionen statt als vcpkg-Paket.

**Einordnung**

- Die teuerste echte Doppelung sind die zwei D-Bus-Stacks unter Linux mit Barrierefreiheit. Ändern ließe sich das nur auf Seiten von AccessKit.
- Der größte Ballast ohne Nutzen ist expat. Es kostet vor allem Aufwand bei der Bewertung von Schwachstellen, nicht Leistung. Loswerden ließe es sich nur mit einem Skia ohne expat, was der vcpkg-Port nicht vorsieht.
- Die mehrfachen Implementierungen für PNG, Deflate und Schriften folgen daraus, dass jedes Backend und lunasvg in sich vollständig ist. Das ist der Preis der Austauschbarkeit (Abschnitt 3.5).
- Die Icons über das aktive Backend statt über plutovg zu rastern, würde einen Rasterer sparen. Es kostete aber die Unabhängigkeit vom Backend und das lineare Blending der Icons, deshalb ist das nicht vorgesehen.

Die Abhängigkeiten von AccessKit (zbus) sind am aktuellen Upstream-Stand geprüft, nicht am Archiv von Release 0.23.2. Den Zweck von expat in Skia nennt das Portfile, in Skias Quellen ist er nicht nachgeprüft.

### 24.3 Einstellungen über Umgebungsvariablen

Viele Einstellungen lassen sich beim Start eines Programms über Umgebungsvariablen setzen, ohne den Code zu ändern. Das ist praktisch zum Ausprobieren und für Tests: `NGUI_CONTROL_LOOK=haiku ./meinprogramm` startet ein Programm im Haiku-Look.

| Variable | Wirkung |
|---|---|
| `NGUI_PLATFORM` | Fenstersystem, etwa `headless` für den Betrieb ohne Bildschirm |
| `NGUI_BACKEND` | Renderer, etwa `blend2d` |
| `NGUI_RENDERER` | `gpu`: über die Grafikkarte zeichnen |
| `NGUI_CONTROL_LOOK` | Look beim Start (`be`, `haiku`, `flat` oder ein Plugin) |
| `NGUI_LOOK_PATH` | Verzeichnisse mit Look-Plugins, getrennt wie bei `PATH` |
| `NGUI_WINDOW_FRAMES` | `look`: Fensterrahmen im Stil des Looks; `look:id`: im Stil des Looks `id` |
| `NGUI_COLOR_SCHEME` | `light`, `dark` oder `system` |
| `NGUI_ACCENT_COLOR` | `look`: die Akzentfarbe des Looks statt der des Systems; `#rrggbb`: eine eigene |
| `NGUI_BLENDING` | `linear`: Farben in linearem Licht mischen |
| `NGUI_COMMAND_KEY` | `ctrl`: Strg statt Alt als Command-Taste für Shortcuts (Windows, Linux) |
| `NGUI_ICON_DIR` | Verzeichnis mit Haikus Icons für `GetSystemIcon()` |
| `NGUI_LANGUAGE` | Sprache der Oberfläche, `x-pseudo` für die Pseudo-Lokalisierung |
| `NGUI_REMOTE_CONTROL` | `1`: Fernsteuerung erlauben |
| `NGUI_RECORD` | Datei, in die die Eingaben aufgezeichnet werden |
| `NGUI_TRACE_FRAME` | `1`: Klicks auf Fensterrahmen, die NewGUI zeichnet, nach stderr protokollieren (was das Fenstersystem und das Fenster daraus machen) und den Teil des Rahmens unter der Maus, zur Fehlersuche |
| `NGUI_MATERIAL` | nur macOS: welche View das Material hinter Menüs zeichnet, zum Vergleichen: `glass` (Voreinstellung), `glass-clear` (`NSGlassEffectView` von macOS 26, wo vorhanden, sonst `menu`), `menu`, `popover`, `hud`, `sheet` (`NSVisualEffectView` mit diesem Material) |
| `NGUI_UPDATE_SNAPSHOTS`, `NGUI_SNAPSHOT_DIR`, `NGUI_SNAPSHOT_REPORT_DIR` | Snapshot-Tests: Referenzen erneuern, Ablageort, Bericht |

---

## 25. Grenzen und bewusste Entscheidungen

### 25.1 Abweichungen von Haiku

Nicht alles aus Haiku ist übernommen, und manches macht NewGUI absichtlich anders. Die wichtigsten Entscheidungen mit ihren Gründen:

| Thema | Entscheidung und Grund |
|---|---|
| **Pixelgenauigkeit** | Die Looks sind Zeile für Zeile übertragen, verglichen wird aber mit eigenen Referenzbildern, nicht mit Bildschirmfotos von Haiku. Haikus app_server rastert anders als Skia, ein Pixelvergleich würde vor allem diese Unterschiede messen. |
| **Speichern von Objekten** | Haiku kann Views als Nachricht speichern und wiederherstellen („Archivierung“), daraus entstanden die „Replicants“: Teile eines Programms, die man in ein anderes einsetzen kann. Beides entfällt mitsamt den Mitteln zur Binärkompatibilität mit BeOS. |
| **Icon-Format** | Haikus kompaktes Vektorformat HVIF wird nicht unterstützt; alle Icons liegen als SVG vor. Das HVIF-Icon einer Anwendung (aus ihrer Ressourcendatei) macht der Konverter in `data/icons/haiku/tools/` beim Portieren zu einem SVG. |
| **Dateisystem-API** | Haikus Storage Kit fehlt. Dateien erscheinen als Pfade (UTF-8) statt als Haikus Dateireferenzen. |
| **Haikus Anwendungen** | Dateimanager (Tracker), Taskleiste (Deskbar) und Haikus eigener Dateidialog sind nicht übertragen. Der Dateidialog kommt vom Betriebssystem, die Druckdialoge sind eigene Fenster. |
| **Warten auf Dialoge** | `Go()` von `BAlert` und Popup-Menüs blockiert nicht, sondern meldet das Ergebnis später (Abschnitt 4.5). Das verhindert Verklemmungen zwischen Fenster-Threads. |
| **Globale Objekte** | Haikus globale Zeiger wie `be_app` oder `be_plain_font` gibt es nicht. Stattdessen gibt es `AppMessenger()`, `BFont::Plain()` usw. |
| **Tabellen** | `BColumnListView` ist neu geschrieben statt übertragen, damit alles unter der MIT-Lizenz bleibt. |
| **Drehen und Spiegeln** | Gezeichnet wird ohne beliebige Drehung oder Verzerrung; Text lässt sich nur in Vierteldrehungen drehen. Haikus Controls brauchen nicht mehr. |
| **Invertieren** | Haiku invertiert an einigen Stellen Farben, um etwas hervorzuheben. Den gedrückten Button des BeOS-Looks dunkelt NewGUI stattdessen halbtransparent ab; die Auswahl in `BTextView` zeigt es wie Haiku in invertierten Farben, und `BColumnListView` hebt wie bei Haiku mit Systemfarben hervor. |
| **Drag & Drop unter Wayland** | nur Dateien und Text, und nur hinein, bis SDL mehr kann (Abschnitt 15.3). |
| **Benachrichtigungen unter macOS** | nur für Programme in einem App-Bundle, eine Vorgabe von macOS. |
| **Gesperrte Untermenüs** | Ein gesperrter Menüeintrag mit Untermenü wird nicht hervorgehoben und öffnet sein Untermenü nicht, wie jeder andere gesperrte Eintrag. Haiku öffnet es mit gesperrten Einträgen, sodass der Eintrag benutzbar aussah (ADR-117). |
| **Menü-Taste** | Haikus Menü-Taste als Modifier für Shortcuts gibt es nicht. Die Menü-Taste der PC-Tastatur öffnet stattdessen das Kontextmenü. |

**Wo NewGUI über Haiku hinausgeht:** Look-Wechsel zur Laufzeit und pro Fenster, Look-Plugins mit Prüfung der Kompatibilität, das Überlaufmenü „»“ in der Menüleiste, rechts-nach-links geschriebener Text, Anbindung an Screenreader, Hell/Dunkel und Akzentfarbe des Systems mit sofortiger Übernahme, abgesicherte Fernsteuerung, Aufzeichnen und Wiedergeben von Eingaben, ein Test-Kit mit automatischer Layout-Prüfung, Export als SVG und PDF sowie Zeichnen über die Grafikkarte.

### 25.2 Was nur beim Portieren von Haiku-Programmen hilft

NewGUI bildet Haikus API so vollständig nach, dass sich Haiku-Programme mit wenigen Änderungen übertragen lassen. Dafür gibt es einige Teile, die nur für solche Portierungen von Nutzen sind. Wer ein neues Programm schreibt, braucht sie nicht. Gemessen am ganzen Code sind sie klein.

**Platzhalter ohne Wirkung.** Diese Funktionen gibt es nur, damit Haiku-Quelltext unverändert kompiliert. Jeder Platzhalter ist nur wenige Zeilen lang:

| API | Verhalten in NewGUI |
|---|---|
| `BMenuBar::SetBorder()` / `Border()`, `BMenuBarBorder` | gespeichert, ändert nichts (auch bei Haiku nicht) |
| `BViewFlag::FullUpdateOnResize` | ohne Wirkung, eine View wird immer ganz aufgezeichnet (Abschnitt 3.6) |
| `BSlider::SetSnoozeAmount()` | gespeichert; NewGUI folgt der Maus über Ereignisse statt über eine Warteschleife |
| `BFontMetricMode` (Bildschirm oder Druck) | beide liefern dasselbe, wie bei Haiku |
| `BFontMode`-Flags außer Familie, Schnitt, Größe, Spacing und False Bold | angenommen und ignoriert |
| `BWindow::Flush()`, `Sync()` | tun nichts, weil es keinen app_server gibt |
| `BWindow::IsOffscreenWindow()` | immer `false` |
| `BWindow::Activate(false)` | tut nichts |
| `BWindow::SetWindowAlignment()` / `GetWindowAlignment()` | prüfen und speichern die Werte, bewegen das Fenster aber nicht (Haikus app_server tut es auch nicht) |
| `BFilePanel::SetHideWhenDone()` | ohne Wirkung, die Dialoge des Systems schließen immer |
| `BMenu::IsRedrawAfterSticky()` | immer `false`, wie bei Haiku |
| `BTextView::SetColorSpace()` | nur gespeichert, weil es kein Offscreen-Bitmap gibt |
| `BMessenger::IsTargetLocal()`, `BInvoker::IsTargetLocal()` | immer `true`, es gibt nur Ziele im eigenen Prozess |
| `BLocker::Lock()` | Rückgabe immer `true` |

**Altformate aus der BeOS-Zeit.** Einige Datenformate stammen aus den 1990er-Jahren und spielen heute nur noch für alten Code eine Rolle:

| Was | Wofür | Umfang |
|---|---|---|
| **Zeigerdaten im Format von BeOS R5** (`BCursor` aus 68 Bytes, 16 × 16 Pixel mit 1 Bit, Abschnitt 13.5) | alter BeOS- und Haiku-Code | klein, Teil von `Cursor.cpp` (277 Zeilen) |
| **Pixelformate mit 15 und 16 Bit, Big-Endian-Varianten, `Gray1`, `RGBA15`** in `BBitmap` samt Haikus Farbumwandlungen | Bilddaten aus Haiku-Programmen; heutiger Code nutzt RGBA mit 32 Bit | `ColorConversion.cpp`, 517 Zeilen |
| **`BUnicodeBlock`** mit Haikus 71 Konstanten, die bei U+FFFF enden | Haiku-Code; `IncludesBlock()` mit beliebigen Zeichenbereichen ist die heutige Form | klein |
| **`BFontSpacing::Bitmap` und `Fixed`** | stammen aus der Zeit der Bitmap-Schriften | klein |
| **Raster der Haiku-Systempalette** in `BColorControl` (`ColorForIndex()`, `IndexForColor()`, Haikus Tabelle mit 256 Farben) | ein Haiku-Erbstück, als NewGUI-Option | klein |

**Haikus API-Breite neben moderneren Wegen.** Einige Funktionen sind voll funktionsfähig, aber für neuen Code nicht die beste Wahl:

- Die **zeichenweisen Messfunktionen von `BFont`** (`GetEscapements()` mit `BEscapementDelta`, `GetEdges()`, `GetBoundingBoxesAs…()`, `GetGlyphShapes()`, `GetTruncatedStrings()`) messen wie Haikus app_server jedes Zeichen einzeln, ohne Kerning. Neuer Code misst besser mit `StringWidth()` oder `TextLayout`, die den Text richtig formen (Abschnitt 10.1).
- **`BWindowType` mit `SetType()`** fasst Paare aus Window-Look und Feel zusammen. Neuer Code setzt beides direkt mit `SetLook()` und `SetFeel()` (Abschnitt 4.2).

**Was trotz Haiku-Herkunft nicht entbehrlich ist.**

- **Nachrichten, Looper, Layout, Controls und `B_TRANSLATE()`** sind die Grundlage der Bibliothek.
- **Scripting mit `ngui-hey`** ist für Automatisierung und Tests nützlich, ganz unabhängig von Haiku (Kapitel 20).
- **Haikus Icons, die MIME-Datenbank, die Datei-Icons wie im Tracker, die Fensterrahmen der Looks und der Halo** sind keine Hilfen fürs Portieren, sondern Haikus Erscheinungsbild. Sie sind optional, aber gewollt.
- **Die interne Kompatibilitätsschicht** (`src/compat`, rund 2.800 Zeilen) samt den 1:1-Ports der Looks (rund 12.500 Zeilen) und der Fensterrahmen (rund 1.000 Zeilen) ist für Anwendungen unsichtbar. Sie hält die Looks, die Fensterrahmen und den übertragenen Zeichencode einiger Controls (etwa `BBox`, `BMenu`, `BSlider`, `BTabView`) nah an Haikus Original (Abschnitt 11.2). Entbehrlich wäre sie nur, wenn man diesen Code neu schriebe; dann ließen sich Verbesserungen aus Haiku nicht mehr einfach übernehmen.

**Eine Haiku-Konvention mit Wirkung für alle Benutzer.** Wie bei Haiku liegt die Command-Taste auf PC-Tastaturen standardmäßig auf **Alt**. Kopieren ist also Alt+C, nicht Strg+C wie unter Windows und Linux üblich. Das ist kein entbehrlicher Code, aber eine Gewohnheit aus Haiku, die Benutzer anderer Systeme überraschen kann. Deshalb lässt sie sich umstellen: `BApplication::SetCommandKey(BCommandKey::Control)` oder `NGUI_COMMAND_KEY=ctrl` tauscht Alt und Strg, so wie Haikus Tastatureinstellungen es für Windows- und Linux-Gewohnheiten anbieten (Abschnitt 4.3).

---

## Glossar

| Begriff | Erklärung |
|---|---|
| **Antialiasing** | Mischt an schrägen und runden Kanten Zwischentöne ein, damit sie nicht treppig aussehen. |
| **API** | Application Programming Interface: die Klassen und Funktionen, die ein Programm benutzt. |
| **Backend** (Renderer) | Die Grafikbibliothek, die eine DisplayList in Pixel umsetzt, etwa Skia oder Blend2D. |
| **BeOS / Haiku** | BeOS: Betriebssystem der Firma Be Inc. aus den 1990er-Jahren. Haiku: sein freier Nachfolger, Vorbild von NewGUI. |
| **Canvas** | Die Fläche, auf der Views ihre Zeichenbefehle aufzeichnen. |
| **Clipping** | Beschränkt das Zeichnen auf einen Bereich; was außerhalb liegt, wird nicht gezeichnet. |
| **Control** | Ein Baustein der Oberfläche, den der Benutzer bedient und der einen Wert hat, etwa Button, Checkbox oder Slider. |
| **DisplayList** | Die aufgezeichnete, unveränderliche Folge von Zeichenbefehlen einer View oder eines Fensters. |
| **Feel** | Wie sich ein Fenster gegenüber anderen verhält: normal, modal oder schwebend. |
| **Fokus** | Die View, die gerade die Tastatureingaben erhält. |
| **Fuzzing** | Automatisches Testen mit Millionen zufällig veränderter Eingaben, um Abstürze zu finden. |
| **Glyphe** | Das Bildchen eines Zeichens in einer bestimmten Schrift. |
| **Graphem** | Ein Zeichen, wie der Leser es wahrnimmt, auch wenn es im Speicher aus mehreren Teilen besteht. |
| **Handler** | Ein Objekt, das Nachrichten empfängt und bearbeitet, etwa eine View. |
| **Headless** | Betrieb ohne Bildschirm und Fenstersystem, für Tests. |
| **IME** (Input Method Editor) | Ein Hilfsprogramm, mit dem man Schriften wie Chinesisch oder Japanisch über die Tastatur eingibt. |
| **Layout** | Die automatische Anordnung von Views anhand ihrer Mindest-, Wunsch- und Höchstgrößen. |
| **Look** | Das Aussehen der Controls; austauschbar (`be`, `haiku`, `flat`, Plugins). Bei Fenstern bezeichnet Window-Look zusätzlich die Art des Rahmens. |
| **Looper** | Ein Objekt mit eigenem Thread, das Nachrichten nacheinander abarbeitet; Fenster und Anwendung sind Looper. |
| **Messenger** | Die Adresse eines Loopers oder Handlers, über die man ihm Nachrichten schickt. |
| **MIME-Typ** | Eine standardisierte Bezeichnung für Datenformate, etwa `text/plain` oder `image/png`. |
| **Modal** | Ein Fenster, das andere Fenster sperrt, bis es geschlossen ist, etwa ein Dialog. |
| **Nachricht** (`BMessage`) | Ein Datenpaket mit einem Code und beschrifteten Feldern, über das alle Teile einer Anwendung kommunizieren. |
| **Plattformschicht** | Der Teil von NewGUI, der zwischen Toolkit und Betriebssystem übersetzt. |
| **Rastern** | Aus Zeichenbefehlen die einzelnen Pixel berechnen. |
| **Reproduzierbarer Build** | Ein Build, der aus demselben Quellcode immer bitgenau dieselben Dateien erzeugt. |
| **SBOM** | Software Bill of Materials: eine Stückliste aller Fremdbibliotheken eines Programms. |
| **Screenreader** | Ein Programm, das blinden und sehbehinderten Menschen den Bildschirminhalt vorliest. |
| **Scripting** | Hier: das Abfragen und Steuern einer laufenden Anwendung über Nachrichten (Haikus Protokoll), keine eingebettete Skriptsprache. |
| **Shaping** | Das Umwandeln einer Zeichenfolge in die passenden Glyphen einer Schrift, mit Ligaturen und Kerning. |
| **SLSA-Provenance** | Ein signierter Nachweis, aus welchem Quellcode und mit welchem Build eine Datei entstanden ist. |
| **Snapshot-Test** | Ein Test, der ein Ergebnis (Bild, Text) mit einer gespeicherten Referenz vergleicht. |
| **Specifier** | Ein Glied in der Adresse einer Scripting-Anfrage, etwa „View namens slider“. |
| **Thread** | Ein unabhängig ablaufender Teil eines Programms; mehrere Threads laufen gleichzeitig. |
| **Toolkit** | Eine Bibliothek mit den Bausteinen für grafische Oberflächen. |
| **View** | Ein Baustein im Fenster, sichtbar (Button, Liste) oder als Behälter für andere Views. |
| **vcpkg** | Ein Paketmanager für C++-Bibliotheken; er besorgt NewGUIs Abhängigkeiten. |
