# Translating FRIK

One file translates FRIK's page in Mods Config FO4 VR, FRIK's in-VR configs and its HUD messages:
`FRIK_<language>.txt`.

FRIK ships German (`de`), French (`fr`), Spanish (`es`), Italian (`it`), Polish (`pl`), Brazilian Portuguese (`ptbr`),
Russian (`ru`), Japanese (`ja`), Korean (`ko`), Simplified Chinese (`zhhans`) and Traditional Chinese (`cn`). They are
translated by machine, so a better wording of one is welcome: start from its file, as `FRIK_de.txt` for German, and
keep its name.

## Make the File

1. Copy `FRIK_en.txt`, which FRIK installs in `Data\Interface\Translations`, to `FRIK_<language>.txt`. `<language>` is
   your game's code for the language, as in its own `Fallout4_<language>.txt` there (`de`, `fr`, `ru`). For a language
   FRIK ships, start from its file instead.
2. Change the text after each tab, and keep the key before it.
3. Keep `{}`: FRIK puts a value there, as a number of seconds. `\n` is a line break.
4. The `frikText.config.` keys are FRIK's page in Mods Config. Keep the `<font ...>` tags of a text that has them: they
   color its first words. A `frikText.config.label.` text is a short label that several rows share, as **Headset up**
   in each posture.
5. The `frikText.main.`, `body.`, `pipboy.`, `weapon.`, `common.`, `footer.` and `selfie.` keys are the in-VR configs,
   in capitals as they show them. Keep a button's lines short: a word too wide for its button is drawn smaller.
6. The `frikText.notify.` keys are the HUD messages.
7. The `f4cf.` keys at the end are words FRIK's controls share with other mods, as the VR keyboard's.
8. Save it as UTF-8.

## Install and Test It

- Put it in `Data\Interface\Translations`, beside the English file. With a mod manager, make a mod of its own that has
  only `Interface\Translations\FRIK_<language>.txt`, loaded after FRIK so it wins over the file FRIK ships for that
  language.
- The texts are in the language of Mods Config's menu: the game's, or the one picked under **Language** on the front
  page of **Mods Config FO4 VR**. Without Mods Config, they are in the game's language. A text your file lacks shows in
  English.
- To see an edit, pick another language there, Save, then pick yours again and Save: the file is read again, with no
  restart. An in-VR config shows it the next time it opens.
- The log says how many texts your file lacks: `Documents\My Games\Fallout4VR\F4SE\FRIK.log`. Set **Log level** to
  **Debug**, in the **Developer** section of FRIK's page in Mods Config, to have it list them.

## Share It

You may publish your translation as a mod of its own, with only the file. Contributions are welcome too: send it on
[GitHub](https://github.com/rollingrock/Fallout-4-VR-Body/issues) or Nexus, and it ships with FRIK.
