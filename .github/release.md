Full body trackers for SteamVR, simulated from your headset and controllers.

> [!IMPORTANT]
> This is a test version. It passes its own tests, but it still needs to be confirmed with real headsets and games.

## Download

- **Windows:** `FBT-Simulation-Setup.exe`. Close SteamVR, open it and press **Install**.
- **Linux:** `shauna_fbt_simulation-linux.zip`. Close SteamVR and unzip it into `~/.local/share/Steam/steamapps/common/SteamVR/drivers`.
- `shauna_fbt_simulation-windows.zip` is the same as the installer, to copy it by hand.

## New

- **Bed mode:** lie in your bed while your avatar lies on the floor of the game. Turn it on in **Home** and set the height of your bed.
- **Discord:** a button in the menu takes you to [our server](https://discord.gg/exqpxj7ZhU).
- **Legs:** moving them with trigger + stick is on again if an old version left it off. If you had turned it off yourself, turn it off once more in **Controllers**.
- **Space drag:** with toggle, it no longer misses a press right after you lift a leg.

## If your antivirus warns you

The installer is new and it is not signed. In a previous build, Microsoft Defender said `Wacatac.B!ml` and SecureAge said `Malicious`. The `!ml` means that a machine learning model guessed it, not that it matched a known virus.

These files are built by GitHub from the code of this repository. Check that yours has the SHA-256 below:

```powershell
Get-FileHash FBT-Simulation-Setup.exe
```

If it is different, do not open it.

<details>
<summary>En español</summary>

**Windows:** cierra SteamVR, abre `FBT-Simulation-Setup.exe` y pulsa **Instalar**. **Linux:** cierra SteamVR y descomprime `shauna_fbt_simulation-linux.zip` en `~/.local/share/Steam/steamapps/common/SteamVR/drivers`.

**Novedades:**

- **Modo cama:** acuéstate en tu cama y tu avatar queda acostado en el suelo del juego. Actívalo en **Inicio** y pon la altura de tu cama.
- **Discord:** un botón del menú te lleva a [nuestro servidor](https://discord.gg/exqpxj7ZhU).
- **Piernas:** moverlas con gatillo + stick se vuelve a encender si una versión anterior lo dejó apagado. Si lo habías apagado tú, apágalo otra vez en **Mandos**.
- **Space drag:** con «Alternar», ya no se pierde una pulsación justo después de levantar una pierna.

**Si tu antivirus avisa:** el instalador es nuevo y no está firmado. El `!ml` de `Wacatac.B!ml` significa que lo supone un modelo de aprendizaje automático, no que coincida con un virus conocido. Compara el SHA-256 de tu archivo con el de abajo y, si es distinto, no lo abras.

</details>
