# StackShift

Symulator magazynu 3D w C++20. Dwa roboty poruszają się nad pionowymi stosami, przekładają pojemniki i dowożą towar do wspólnego stanowiska. Ten sam silnik obsługuje interaktywne demo raylib, testy oraz eksperyment konsolowy.

![Wybór latarki z 18 par robot i pojemnik](docs/plan.png)

## Windows

Potrzebne są Visual Studio 2022 z pakietem do programowania aplikacji klasycznych w C++, Windows SDK, CMake 3.24+ oraz sterownik OpenGL 3.3. Interfejs ładuje Segoe UI z katalogu C:/Windows/Fonts. Pierwsza konfiguracja pobiera raylib 5.5 z GitHuba i sprawdza SHA-256 archiwum.

W PowerShell w katalogu projektu uruchom

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\StackShift.exe
```

W Visual Studio otwórz `build/StackShift.sln`, ustaw **StackShift** jako projekt startowy i naciśnij **Ctrl + F5**.

Dodatkowe polecenia

```powershell
# Własna siatka, dwa roboty, pusta kolejka
.\build\Release\StackShift.exe 12 8 6
# Porównanie strategii
.\build\Release\compare.exe
# Testy silnika i eksperymentu
ctest --test-dir build -C Release --output-on-failure
# Test okna z automatycznym zamknięciem i zrzutami w katalogu roboczym
Push-Location build
.\Release\StackShift.exe --smoke
Pop-Location
```

Wymiary X i Y przyjmują wartości 5–26, głębokość 4–20. Do samego silnika i konsoli można dodać przy konfiguracji `-DSTACKSHIFT_GUI=OFF` i pominąć pobieranie raylib.

## Analityka

Kliknij **Analityka** pod przyciskiem Auto. [Statystyki](docs/stats.png) pokazują bieżącą sesję. Symulacja działa dalej, chyba że włączysz pauzę. Wykorzystanie to procent czasu spędzony na jeździe, pracy chwytaka i wydawaniu. Postoje oznaczają zaplanowane czekanie, a bezczynność oznacza brak zadania. Plany A* to liczba przydzielonych tras obliczonych przez Space-Time A*, nie liczba kolizji.

W zakładce **Porównanie** klikaj liczby, aby ustawić 10, 25 lub 50 zamówień, odstęp 4, 8 lub 12 kroków oraz pomiar po 600, 1200 lub 2400 krokach. Wybierz **Uruchom test**. Trzy osobne symulacje działają w tle na kopiach układu początkowego wyznaczonego przez seed i wymiary. Losowanie bez zwracania daje identyczne produkty i chwile zamówień w każdym trybie. Test pomija późniejsze dostawy i ręczne zmiany magazynu.

![Porównanie trzech trybów](docs/benchmark.png)

Wykres liczy wydania do wybranego kroku. Tabela obejmuje pełną kolejkę. Średni i maksymalny czas liczymy od wpływu zamówienia do wydania. Dystans i wykorzystanie uwzględniają powroty do baz. **Eksport CSV** zapisuje wyniki obok programu. Aby odtworzyć przykład, wybierz Demo, 25 zamówień co 8 kroków i pomiar w kroku 600. W tym teście średnia dla dwóch robotów spadła ze 113,08 do 23,28 kroku po włączeniu optymalizacji.

## Automatyczna symulacja

Kliknij **Auto: wyłączone** nad mapą. Roboty ruszą, a silnik co 10–18 kroków spróbuje dodać zlecenie. Gdy kolejka ma już o jedno zadanie więcej niż jest robotów, generator poczeka. Co 200 kroków zmienia się popularny produkt. Gdy przewidywany zapas spadnie poniżej dwóch trzecich pojemności, system zamawia dostawę, preferując produkty z małym zapasem i wyższym popytem. Miejsce dostawy jest losowane spośród dostępnych stosów.

Możesz dodawać własne zlecenia, zmieniać prędkość i używać pauzy. Wyłączenie Auto zatrzymuje generator, a roboty kończą przydzielone zadania. Restart wyłącza Auto. Testy obejmują 1200 kroków dla jednego i dwóch robotów.

## Losowanie planszy

Przy starcie program losuje [układ planszy](docs/seed.png). Losowane są wysokości stosów i rozmieszczenie pojemników, a liczba sztuk każdego produktu pozostaje taka sama. Kliknij pole **Seed**, wpisz od 1 do 9 cyfr i zatwierdź przez **Wczytaj** lub Enter. **Losuj** wybiera nowy seed. **Demo** (seed 0) przywraca stały układ z przykładów poniżej.

Restart i zmiana trybu zachowują seed. Wczytanie planszy, restart lub zmiana trybu przywracają początkowe rozmieszczenie, usuwają bieżące zamówienia i ręczne dostawy oraz włączają pauzę. Seed odtwarza układ początkowy dla tych samych wymiarów. Tryb konsolowy korzysta ze stałej planszy demonstracyjnej.

## Demo w dwie minuty

Najpierw kliknij **Demo**, aby odtworzyć podane lokalizacje i czasy.

Najedź na **?** obok nazwy trybu, aby zobaczyć [krótkie wyjaśnienie](docs/help1.png). Dla porównania zamów mysz jako pierwszą w obu trybach dwóch robotów. Bez optymalizacji R1 pobiera #7 z E3 w 28 krokach, a po porównaniu 22 par wybiera #104 z B1 i wydaje produkt w 16 krokach.

[Stan początkowy](docs/start.png) to pusta kolejka, pauza i magazyn 5 × 5 × 4. Zmiana trybu i restart przywracają początkowy zapas. Kliknij **+ Nowe zamówienie**, aby wysunąć [katalog](docs/catalog.png). Wybierz produkt i kliknij **Zamów**. Katalog pozostaje otwarty, więc możesz dodać kilka zleceń. Kliknij **Zwiń produkty**, aby zobaczyć [pełną listę](docs/orders.png) z maksymalnie dziesięcioma wierszami naraz. Przewijaj kółkiem nad listą lub przeciągnij suwak. W każdym teście dodaj opisane zamówienia, potem wciśnij **Start**.

1. W trybie **2 roboty – optymalizacja** zamów latarkę. Panel **Plan** pokazuje 9 sztuk i 18 par. Wygrywa R1 z pojemnikiem #8 w A4. Dojazd zajmuje 4 kroki, pobranie 3, transport 4, obsługa 5. Łącznie 16 kroków. Najbliższa para R2 i #111 wymaga jednego przełożenia i 24 kroków. Przełączaj **Stos** i **Plan** lub kliknij dowolne zamówienie na liście.
2. Po restarcie zamów lampki i termos. [Planista](docs/demo.png) wybiera lampki #159 w C5 i termos #2 w C2. R2 czeka 8 kroków na bezpieczny przejazd. Łącznie 2 przełożenia, powrót obu robotów po 40 krokach.
3. **2 roboty – bez optymalizacji** zachowuje stały przydział w celach demonstracyjnych. Powtórz lampki i termos. R1 wybiera #1 w B2 i odkłada dwie przeszkody w C2. [R2 czeka](docs/conflict.png) na kolumnę z termosem, potem usuwa trzy przeszkody. Łącznie 5 przełożeń i 88 kroków z powrotem do baz.
4. **1 robot** korzysta z tego samego porównania pojemników co zwykły tryb dwóch robotów.

## Dostawy

Kliknij kolumnę na planszy, potem zielone pole **+ Wybierz produkt** w przekroju. W [panelu wyboru](docs/slot.png) kliknij produkt, aby zlecić przewóz do wskazanego poziomu. Możesz również wybrać **Anuluj**.

Druga możliwość jest przydatna przy wielu dostawach. Kliknij **+ Dostawa**, wybierz produkt, kliknij kolumnę na mapie i zielony poziom w [przekroju stosu](docs/delivery.png). Towar trafia na pierwszy wolny poziom od dołu. Nie można nadpisać zajętego pola ani zostawić luki.

Przyciski **+1**, **+5** i **+10** losują produkty i kolumny. [Panel](docs/random.png) pokazuje liczbę zleconych dostaw oraz cel ostatniego przewozu. Po restarcie taka sama sekwencja operacji pozwala powtórzyć losowanie.

Na pauzie dostawa czeka na **Start** lub **Krok**. Niebieskie [stanowisko przyjęcia](docs/receiving.png) podaje kolejny pojemnik. Robot odbiera go w 3 krokach, przewozi i odkłada w 3 krokach. Dopiero wtedy rośnie dostępny zapas. Kolejka zleceń oznacza dostawy niebieskim plusem. Kliknij wpis, by sprawdzić trasę i koszt. Poziomy dla dostaw są rezerwowane z góry. Kolejne dostawy do tego samego stosu odbywają się w ustalonej kolejności.

**Pomiń przyjęcie** pojawia się na karcie robota podczas aktywnej dostawy. Przycisk wykonuje wszystkie kroki do odłożenia jednej sztuki, również dla pozostałych robotów. Zachowuje stan pauzy i pozostawia powrót do bazy do zwykłego odtworzenia.
 Warto zostawić wolne miejsca na przekładanie przeszkód. Przy całkowicie pełnej siatce można zacząć od zamówienia produktu z wierzchu.

## Zapas i kolory

Na początku każdy z 67 pojemników mieści jedną sztukę z katalogu. Numer pojemnika jest stały. Kliknij pole na szynach, żeby zobaczyć zawartość stosu od dna (1) do góry. Pomarańczowe pojemniki zawierają wybrany produkt, różowe są zarezerwowane, niebieskie zawierają pozostałe towary. Ramki miętowa i fioletowa wskazują źródła zleceń R1 i R2.

Liczby przy produktach podają dostępne sztuki. Zatwierdzenie zamówienia rezerwuje konkretną sztukę także na pauzie. Po zarezerwowaniu dziewięciu latarek dziesiątej nie da się zamówić. Przełożenie przenosi zawartość razem z pojemnikiem. Na końcu obsługi produkt i pojemnik opuszczają magazyn. Status Wydano oznacza zakończenie obsługi, Gotowe oznacza zakończenie trasy przypisanej do zadania.

| Sterowanie | Działanie |
| --- | --- |
| Spacja | Start, pauza lub wznowienie |
| N | Jeden krok i pauza |
| R | Restart bieżącego scenariusza |
| Prawy przycisk myszy i przeciąganie | Obrót |
| Kółko | Przybliżenie |
| Przycisk 1× / 2× / 4× | Zmiana prędkości, bazowo 3 kroki na sekundę |

## Space-Time A*

Wybierz **Demo**, **2 roboty – optymalizacja** i zamów dwie latarki przed startem. W [planie drugiego zlecenia](docs/routing.png) widać dwa dodatkowe pola i dwa kroki postoju. Wydanie następuje w kroku 24. Objazd i postój są już uwzględnione w kosztach. Czekanie w podsumowaniu obejmuje również zajętość robota i blokadę stosu.

[Planista tras](routing.cpp) sprawdza zamówienia, dostawy i przygotowanie towarów. Jeżeli najkrótsza trasa po siatce jest wolna, silnik używa jej od razu. Przy konflikcie A* przeszukuje stany opisane polem, krokiem czasu i numerem następnej operacji. Robot może jechać w czterech kierunkach albo czekać. Wjazd na zajęte pole i zamiana miejsc są zabronione. Przed podniesieniem, odłożeniem lub obsługą planista sprawdza dostępność pola przez wszystkie kroki tej czynności.

Dolnym ograniczeniem czasu jest suma odległości Manhattan między pozostałymi punktami oraz kosztów operacji. Planista preferuje wcześniejsze wydanie lub odłożenie dostawy, następnie wcześniejszy powrót i mniejszą liczbę ruchów. Sprawdza też bezpieczny powrót do bazy. Horyzont wyszukiwania wynika z możliwości przeczekania wszystkich rezerwacji w prywatnej bazie.

## Silnik i rezerwacje

- [sim.hpp](sim.hpp) i [sim.cpp](sim.cpp) definiują stan. Jeden krok kosztuje przejazd o jedno pole, trzy kroki kosztuje każda operacja chwytaka, pięć kroków zajmuje wydanie. [main.cpp](main.cpp) interpoluje ruchy i przekazuje polecenia.
- [sim.cpp](sim.cpp) tworzy migawkę zatwierdzonych tras i oblicza końcowy układ stosów oraz chwile ich zwolnienia. Po wydaniu lub odłożeniu dostawy robot może ruszyć prosto do następnego zadania. Nowe zlecenie może też przerwać trwający powrót. Planista zachowuje powrót do bazy, gdy brakuje kolejnego zadania lub bezpieczne połączenie tras nie daje korzyści. Pula wątków dostaje osobne zadanie dla każdej pary robot i dostępny egzemplarz, również gdy egzemplarz jest właśnie przekładany.
- Koszt obejmuje oczekiwanie od złożenia zamówienia, dojazd, usunięcie przeszkód wraz z powrotami, pobranie, transport i obsługę stanowiska. Przy łączeniu tras liczy się dojazd z miejsca zakończenia poprzedniej operacji. Przy równym czasie rozstrzygają liczba przełożeń, czekanie, numer robota i numer pojemnika. Punktem odniesienia jest najkrótszy dojazd, przy remisach najlepszy czas wydania.
- Dyspozytor sprawdza zapas, rezerwacje, pojemność i trasę przed przyjęciem planu. Przetwarza zamówienia po kolei, bez zmieniania przyjętych wcześniej planów. Czas na panelu opisuje całą realizację, nie odlicza pozostałych kroków.
- Plan zawiera liczbę potrzebnych miejsc w każdej zablokowanej kolumnie i sekwencję pól. Indeks 0 oznacza następny krok. Kolejne pozycje wyznaczają odcinki. Dyspozytor wyklucza zajęcie tego samego pola oraz przejazd po tej samej krawędzi w przeciwnych kierunkach. Operacje chwytaka i wydanie utrzymują pole przez cały czas obsługi. Stanowisko jest osobnym polem poza siatką.
- W trybie bez optymalizacji konflikt trasy przesuwa wyjazd z prywatnej bazy do pierwszego bezpiecznego terminu. Cały zatwierdzony plan trafia do robota jednym przypisaniem. Pozostałe roboty widzą wszystkie jego rezerwacje. Dopiero po zatwierdzeniach silnik wykonuje krok.

## Eksperyment sezonowy

[compare.cpp](compare.cpp) wykorzystuje fikcyjne tygodniowe liczby zamówień sprzed grudnia. Lampki mają 12 zamówień, termosy 19, słuchawki 8. Reguła świąteczna podwaja wynik lampek. Robot odsłania je przed szczytem, bez wizyty na stanowisku. W wariancie reaktywnym czeka do pierwszego zamówienia.

Oba warianty zaczynają z kopią tego samego magazynu. Od kroku 100 co 18 kroków wpływa pięć zamówień. Pozycje 1, 3 i 5 dotyczą lampek przy trafnej prognozie lub termosów przy nietrafnej. Pozostałe dotyczą myszy i zegara. Czas liczony jest od wpływu do zakończenia obsługi na stanowisku. Przełożenie oznacza odłożenie pojemnika blokującego, także przed szczytem.

| Prognoza | Strategia | Średnia | Maksimum | Przełożenia (w tym przed szczytem) | Ostatnie wydanie od szczytu |
| --- | --- | ---: | ---: | ---: | ---: |
| Trafna | Reaktywna | 24,4 | 32 | 5 (0) | 104 |
| Trafna | Z prognozą | 21,6 | 30 | 5 (1) | 102 |
| Nietrafna | Reaktywna | 21,6 | 26 | 5 (0) | 98 |
| Nietrafna | Z prognozą | 24,4 | 36 | 7 (1) | 108 |

Wyniki opisują ten konkretny strumień zamówień.

## Weryfikacja i granice modelu

[tests.cpp](tests.cpp) kontroluje m.in. kompletność inwentarza w każdym kroku, zamówienie podczas przekładania, wydanie całego zapasu i odmowę sprzedaży ponad stan, dziewięć przeszkód nad towarem, brak miejsca, konflikt C2, przecięcia tras, zamianę miejsc, zajęte pole i identyczny przebieg przy 1, 2 i 4 wątkach. Test okna sprawdza również obsługę pauzy, kroku, składania zleceń podczas jazdy i restartu. Workflow Windows buduje aplikację i uruchamia testy konsolowe.

Planista wybiera najkrótszy czas spośród sprawdzonych planów dla pojedynczego zamówienia. W trybie optymalizacji uwzględnia terminy zwolnienia kolumn i korzysta z Space-Time A* przy konfliktach trasy. Przeszkody odkłada zachłannie do pobliskich stosów. Nie szuka globalnego optimum dla całej kolejki. Blokada kolumn do końca kursu jest zachowawcza. Gdy nie powstanie wykonalny plan, silnik odrzuca zlecenie. Zapas wraca przy restarcie. Model pomija transport zewnętrzny do stanowiska przyjęcia, awarie, baterie, przyspieszenie i wpływ głębokości na czas podnoszenia.
