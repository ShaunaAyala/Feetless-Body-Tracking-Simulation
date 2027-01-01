Full body trackers for SteamVR, simulated from your headset and controllers.

> [!IMPORTANT]
> This is a test version. It passes its own tests, but it still needs to be confirmed with real headsets and games.

## Download

- **Windows:** `FBT-Simulation-Setup.exe`. Close SteamVR, open it and press **Install**.
- **Linux:** `shauna_fbt_simulation-linux.zip`. Close SteamVR and unzip it into `~/.local/share/Steam/steamapps/common/SteamVR/drivers`.
- `shauna_fbt_simulation-windows.zip` is the same as the installer, to copy it by hand.

## New

- **Discord profile:** while SteamVR is open, your Discord profile shows FBT Simulation with your headset, the time and links to the website and our server. It never shows your posture. **It is on by default**: turn it off in **More → Show in Discord**.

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

- **Perfil de Discord:** mientras SteamVR está abierto, tu perfil de Discord enseña FBT Simulation con tu visor, el tiempo y enlaces a la web y a nuestro servidor. Nunca enseña tu postura. **Viene encendido**: apágalo en **Más → Mostrar en Discord**.

**Si tu antivirus avisa:** el instalador es nuevo y no está firmado. El `!ml` de `Wacatac.B!ml` significa que lo supone un modelo de aprendizaje automático, no que coincida con un virus conocido. Compara el SHA-256 de tu archivo con el de abajo y, si es distinto, no lo abras.

</details>
