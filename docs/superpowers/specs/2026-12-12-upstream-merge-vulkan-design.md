# Alkuperäisen SafeHousen päivitykset forkkiin ja forkin ominaisuudet Vulkanille

Päivä: 2026-12-12 · Fork: opaak/SafeHouse, haara `graphics-quality` · Alkuperäinen: FridiNaTor1/SafeHouse `main`

## Tarkoitus ja miksi

Fork on jäänyt jälkeen alkuperäisestä projektista. Viimeisen yhdistämisen (fork `fc633a8`, marraskuun puoliväli)
jälkeen alkuperäiseen on tullut 126 committia: julkaisut 0.2, 0.3 ja 0.4. Niissä on Sly 2:n pelibugien korjauksia,
Vulkan-renderöijä (nyt oletus), uudelleenrakennettu Sly 1 omana alimoduulinaan, Sly 3:n edistyminen sekä kartta- ja
välivideoeditori. Käyttäjä haluaa nämä kaikki forkkiin (vaihtoehto C), ja lisäksi sen, että forkin omat ominaisuudet
toimivat myös Vulkanilla eikä vain OpenGL:llä.

Forkin omat ominaisuudet: kentän ja lamppujen varjot, AO, ääriviivat ja niiden maskit, jälkikäsittely (bloom, FXAA,
värimäärittely, terävöitys, skaalaus), Treasure Sense -hehku seinien läpi, Shadow Cloak, texture picker, mallien
vienti ja tuonti, propsit ja sijoitustyökalu, turvatalon trophy-näkymä ja boss-esineet, GPU-ajastimet ja debug-valikon
lisärivit.

## Mitä selvitettiin (lähtötilanne)

- **Vulkan-renderöijä on OpenGL-kääntäjä** (`platform/vulkan/gl_vulkan.cpp`, noin 8000 riviä). Peli kutsuu edelleen
  OpenGL 4.3:n funktioita, ja kun Vulkan on valittuna, glad lataa ne tältä kerrokselta. Kerros nauhoittaa Vulkanin
  komentopuskureita suoraan. Forkin `render.cpp`-koodia ei siis tarvitse kirjoittaa Vulkanille uudestaan, vaan
  kerroksen pitää osata ne GL-kutsut, joita fork käyttää.
- **Kerroksesta puuttuvat seitsemän forkin käyttämää GL-kutsua:** `glPolygonOffset` (merkit, kentän ja lamppujen
  varjojen syvyyspoikkeama, 8 kohtaa), `glCopyImageSubData` (kentän varjokartan kopio; alkuperäinenkin käyttää sitä,
  joten tarkistettava, mitä kerros siitä tekee), `glFramebufferTexture` (lamppujen kuutiokarttojen kerrokset),
  `glTextureView` (lamppupaikat), `glTexImage3D` (post.cpp), `glGetQueryObjectiv` (GPU-ajastimet) ja `glUniform3i`.
- **Sävytinohjelmat käännetään SPIR-V:ksi build-vaiheessa** (`cmake/vulkan_shaders.py`). Ohjelmat ovat
  eksplisiittisessä listassa, ja `gl.cpp` hakee Vulkanilla ohjelman listasta (`IdVulkanProgram`). Forkin uudet
  sävytinohjelmat (noin 25: lsdepth + geom, lsapply, wsapply, wsdebug, smdepth, shadowmap, shadowsoft, tmask, outline,
  ghost, xrayglow, charmask, ao, aoapply, bloomdown, bloomup, fxaa, grade, sharpen, scale, post.vert...) ja forkin
  muutokset jaettuihin (glob.vert/geom/frag, celborder.vert) pitää lisätä listaan muunnelmineen. Käännösvirhe
  näkyy suoraan Actionsissa, mikä on hyvä tarkistus, koska tässä ympäristössä ei ole näytönohjainta eikä Vulkania.
- **Koeyhdistäminen:** 28 ristiriitaista tiedostoa, noin 75 kohtaa. Eniten: `platform/system_settings.h` (11),
  `render.cpp` (10), `game.cpp` (8), `debugmenu.cpp` (6), `main.cpp`, `settings_page.h` (4 kumpikin), loput 1–3.
  `Sly1-Release/save.cpp` on muokattu forkissa (asetustestit) ja poistettu alkuperäisestä (Sly 1 on nyt alimoduuli).
- **Asetustiedosto:** molemmat ovat lisänneet kenttiä samoille paikoille ja kasvattaneet versionumeroa. Fork on
  versiossa 25 (`returnToSafeHouse` offsetissa 424), alkuperäinen omassa numerossaan (`renderer` offsetissa 344).
- **Alkuperäinen on korjannut omalla tavallaan asioita, joita forkkikin on tehnyt** (esim. "ääriviivat pysyvät
  ehjinä veden ja valon edessä", tekstuuripakin ja tekstuurimodien yhdistäminen, FSR 1 -skaalaus). Nämä pitää sovittaa
  yhteen, ei laittaa päällekkäin.

## Tavoitteet

1. Fork sisältää kaiken alkuperäisen `main`-haaran sisällön tämän päivän tilanteessa.
2. Forkin kaikki ominaisuudet toimivat Windowsilla sekä OpenGL:llä että Vulkanilla, samannäköisinä.
3. Windows-build onnistuu Actionsissa (Linux-build myös, koska se tarkistaa käännöksen toisella kääntäjällä).
4. Käyttäjän olemassa olevat asetukset (`Settings.ini` / asetustiedosto) ja tallennukset säilyvät.

## Ei-tavoitteet

- Forkin ominaisuudet Androidilla, iOS:llä, macOS:llä (Metal), Switchillä tai VR:ssä. Alkuperäisen koodi tulee
  mukaan sellaisenaan, mutta forkin lisäykset saavat olla niissä pois päältä.
- Forkin ominaisuudet Sly 1:lle tai Sly 3:lle.
- Alkuperäisen projektin ominaisuuksien muuttaminen.

## Ehdottomasti vältettävää

- Ominaisuus katoaa hiljaa: jos jokin forkin ominaisuus ei vielä toimi Vulkanilla, sen pitää näkyä (debug-valikossa
  tai lokissa), ei vain jäädä piirtämättä.
- Asetukset nollautuvat tai menevät sekaisin päivityksen jälkeen.
- OpenGL-tila hajoaa Vulkanin takia.
- Pelin assetit (Sly 4 -mallit, pelin tekstuurit) päätyvät forkin repoon.

## Rajoitteet

- Käyttäjä soveltaa muutokset PowerShellissä (`git am` patcheille, bundle yhdistämisille), Actions rakentaa ja
  käyttäjä testaa pelissä. Tässä ympäristössä voi tarkistaa vain käännöksen (GCC/Clang, syntaksi) ja
  logiikkatestit, ei näytönohjainta eikä Vulkania.
- Yhdistämiset toimitetaan git bundlena (patchit eivät kanna yhdistämiscommitteja), muut muutokset patcheina.
- Launcherin Update-nappia ei saa käyttää forkin kanssa.

## Vaihtoehdot

- **A. Kaikki kerralla:** yksi yhdistäminen. Nopein, mutta vikaa vaikea paikantaa.
- **B. Julkaisu kerrallaan:** 0.2, 0.3, 0.4/nykyinen omina yhdistäminään ja buildeinaan. Sama määrä ristiriitoja,
  mutta helppo paikantaa.
- **C. Kaikki ja ominaisuudet Vulkanille (valittu).** Käyttäjä valitsi C:n. Yhdistäminen tehdään B:n tavalla
  vaiheittain (oma valintani, koska vika on silloin helppo paikantaa), ja Vulkan-tuki sen päälle.

## Ratkaisut, jotka on jo tehty

- Valittu C (käyttäjä).
- Yhdistäminen julkaisu kerrallaan (oma valintani, ks. yllä).
- Forkin ominaisuudet tehdään Vulkanille lisäämällä puuttuvat GL-kutsut Vulkan-kerrokseen ja sävyttimet SPIR-V-listaan,
  ei kirjoittamalla piirtokoodia erikseen Vulkanille (oma valintani: kerros on tehty juuri tähän, ja molemmat
  renderöijät jakavat silloin saman koodin).
- Oletusrenderöijä: Vulkan sen jälkeen, kun forkin ominaisuudet toimivat sillä. Siihen asti, eli yhdistämisen ja
  Vulkan-tuen välissä, forkin oletus on OpenGL, ettei mikään katoa hiljaa (oma valintani).

- Kun alkuperäinen ja fork ratkaisevat saman asian eri tavoin (ääriviivat veden edessä, tekstuuripakki ja
  tekstuurimodit, FSR 1 ja forkin skaalaus/terävöitys, alkuperäisen Freeze Camera ja forkin "debug-valikko free cameran
  päällä"), forkin nykyinen näkymä ja toiminta jäävät oletukseksi ja alkuperäisen ratkaisu tulee valittavaksi
  asetukseksi, ellei niitä voi yhdistää ilman näkyvää muutosta (oma valintani: käyttäjä on viritellyt forkin
  ulkoasua, eikä sen pidä muuttua päivityksen sivutuotteena).
- **Shift+F1** vie free cameran viimeiseen kohtaan, kuten forkissa (käyttäjä päätti). Alkuperäisen Freeze Camera
  siirtyy näppäimeen Ctrl+F1 Sly 2:ssa (oma valintani: vapaa ja lähellä); Sly 1 ja Sly 3 saavat pitää alkuperäisen
  näppäimen, koska forkin free camera -toimintoa ei niissä ole. Debug-valikko ja DEBUG-MENU.md kertovat näppäimen.

## Vaiheet (rakentajan suunniteltavaksi tarkemmin)

1. **Yhdistäminen 0.2:een** (`e0e1f05` "Version 0.2" ja sitä edeltävät, tai alkuperäisen 0.2-tagi, jos sellainen on).
   Ristiriidat ratkaistaan niin, että molempien toiminnallisuus säilyy. Asetustiedosto yhdistetään yhdeksi uudeksi
   versioksi, jossa ovat molempien kentät, ja vanhat versiot (forkin 24/25 ja alkuperäisen omat) luetaan sisään.
   Forkin oletusrenderöijäksi OpenGL.
2. **Yhdistäminen 0.3:een** (`ee00be5` release-0.3). Sly 1 vaihtuu alimoduuliksi; forkin `Sly1-Release/save.cpp`:n
   asetustestit siirretään sinne, missä asetuksia nyt testataan, tai jätetään pois, jos testattava asia on poistunut.
3. **Yhdistäminen nykyiseen `main`-haaraan.**
4. **Vulkan-kerrokseen puuttuvat GL-kutsut** (lista yllä) ja niiden käyttäytyminen sama kuin OpenGL:llä: syvyyspoikkeama
   (Vulkanin depth bias, pipeline-tilaan tai dynaamisena), osa-alueen kuvakopio, kuutiokarttojen kerrokset ja
   tekstuurinäkymät, ajastinkyselyt, 3D-tekstuurit, `glUniform3i`.
5. **Forkin sävytinohjelmat SPIR-V-listaan** muunnelmineen. Forkin muutokset jaettuihin sävyttimiin (glob,
   celborder) myös muunnelmiin, joita alkuperäinen kääntää (bindless, pull, pullvol, multiview).
6. **Ominaisuus kerrallaan Vulkanilla:** varjot, lamput, AO, ääriviivat ja maskit, jälkikäsittely, Treasure Sense,
   Shadow Cloak, texture picker ja mallien vienti (glReadPixels-polut), propsit, trophy-näkymä, GPU-ajastimet.
   Jokaisesta debug-valikossa tieto, toimiiko se nykyisellä renderöijällä.
7. **Oletusrenderöijäksi Vulkan**, kun vaihe 6 on testattu.

Jokaisen vaiheen jälkeen Actions-build ja käyttäjän testi pelissä ennen seuraavaa.

## Rakentajan päätettäväksi

- Ristiriitojen yksityiskohtainen ratkaisu, kun molempien toiminta säilyy.
- Miten alkuperäisen omat vastaavat ratkaisut (ääriviivat veden edessä, tekstuuripakki, FSR) sovitetaan forkin
  vastaaviin: kumpi jää, vai yhdistetäänkö.
- Kerroksen sisäinen toteutus puuttuville kutsuille.
- Actions-työnkulku: alkuperäisen työnkulku pohjaksi, mutta forkissa ajetaan vähintään Windows ja Linux; muut
  alustat saa jättää pois, jos ne eivät käänny forkin koodilla.
