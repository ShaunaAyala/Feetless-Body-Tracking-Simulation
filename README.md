<p align="center">
  <img src="media/banner.png" alt="FBT Simulation: body trackers for SteamVR, without wearing any" width="100%">
</p>

<p align="center">
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/"><b>Website</b></a> ·
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/#trailer"><b>Trailer</b></a> ·
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html"><b>Pose creator</b></a> ·
  <a href="#install"><b>Install</b></a> ·
  <a href="README.es.md"><b>Español</b></a>
</p>

<p align="center">
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/#download"><img src="media/download.png" alt="Download for Windows" height="44"></a>&nbsp;
  <a href="https://ko-fi.com/shaunaayala"><img src="media/kofi.png" alt="Support me on Ko-fi" height="44"></a>
</p>

**Feetless Body Tracking Simulation** is a SteamVR driver that works out where your body is from your headset and both controllers, and gives it to games as eight trackers: hips, chest, knees, feet and elbows.

<p align="center">
  <img src="media/demo.gif" alt="On the left, a headset and two controllers moving. On the right, the body and trackers worked out from them: standing, on a chair, on the floor and lying down" width="880">
</p>

> [!IMPORTANT]
> This is an early version. It passes its own tests, including one that loads the driver through a stand-in for SteamVR. The first version was used once with a real headset, on Windows, and calibration failed. That is fixed, but this version has not been used yet with a real headset.

## What it does

- **Notices your posture.** Standing, crouching, on a chair, on the floor, on your back, front or side, and on all fours.
- **Takes steps.** The feet stay planted and step when you walk or turn.
- **Lets you choose how you sit and lie down.** 42 poses are included, and you can make your own.
- **Finds the floor.** Standing in a T-pose for a few seconds corrects its height.
- **Has a [menu](#menu)** inside SteamVR and in a window.
- **Moves the legs with your hands,** with [the buttons that you choose](#controller-buttons).
- **Moves the world with your hand,** if you turn on [space drag](#space-drag).
- **Lies in your bed,** if you turn on the [bed mode](#bed-mode).
- **Steps aside in Roblox and Minecraft,** if you turn on the [simple mode](#simple-mode).
- **Speaks English and Spanish.**

It cannot see your legs: what you see in the game will not always match your real body.

## Install

**Windows.** Download `FBT-Simulation-Setup.exe` from [Releases](https://github.com/ShaunaAyala/Feetless-Body-Tracking-Simulation/releases), open it and press **Install**. It does not ask for administrator permissions.

It is not signed, so Windows may say that it does not know the program, and some antivirus may warn you. Each release has the SHA-256 of its files. Check yours with `Get-FileHash FBT-Simulation-Setup.exe`, in PowerShell. If it is the same: **More info → Run anyway**. If it is not, do not open it.

**Linux.** Download `shauna_fbt_simulation-linux.zip` from the same page, or [build it](#build). Close SteamVR and copy the `shauna_fbt_simulation` folder into `~/.local/share/Steam/steamapps/common/SteamVR/drivers`.

Then:

1. Open SteamVR. Eight trackers show up, and they close with it. If they do not appear, turn on `shauna_fbt_simulation` in **Settings → Startup/Shutdown → Manage Add-ons**.
2. Open the [menu](#menu) and set your height.
3. Stand with your arms out to the sides for 2.5 seconds, until you hear two clicks.
4. If you play VRChat, [prepare it once](#vrchat). In other games, calibrate as you would with any other tracker.

Do not use it together with another program that simulates trackers, or you will have each one twice.

## VRChat

With VRChat closed, press **Prepare VRChat** in the [menu](#menu). After that, you only have to press **Calibrate FBT** in the game: the body stands straight, the triggers are pulled for you and you hear two clicks.

The button turns on OSC, One Handed Calibration, Logging and IK Debug Logging, and changes nothing else. If VRChat is open, it waits until you close it. It is only there when something is off. On Linux you have to turn them on by hand, in the settings of VRChat.

The triggers are sent through OSC to port 9000 of this same computer, and only while VRChat is calibrating. If it does not answer, pull both yourself.

## Menu

<p align="center">
  <img src="media/menu.png" alt="The menu: the body with its trackers on the left, and switches for each tracker on the right" width="720">
</p>

- **In SteamVR:** open the dashboard and choose the shoe in the bar at the bottom.
- **On the desktop:** open **FBT Simulation** from the Start menu. On Linux it is `bin/linux64/shauna_fbt_simulation_menu`, in the folder of the driver.

The power button at the top turns all the trackers off or on at once.

Under the body you can see the headset that was detected, and whether a controller is missing. With a cable, Virtual Desktop or ALVR, SteamVR does not always know which Quest it is: you can say it in **More**.

Changes are applied right away. With SteamVR closed, they are saved for the next time.

When the window opens it asks GitHub whether there is a newer version, and nothing else is sent. If there is one, it asks you before updating. You can turn this off in **More**.

To uninstall it on Windows, use the list of installed apps. Your settings and poses stay.

**Discord:** while SteamVR is open, your Discord profile shows FBT Simulation with your headset and the time, never your posture. Turn it off in **More → Show in Discord**.

## Settings

Everything in the menu, and more, is in `settings.json`. It is created the first time, with every option explained inside.

| | Settings and poses | Log |
|---|---|---|
| Windows | `%APPDATA%\shauna.fbt.simulation` | `%LOCALAPPDATA%\shauna.fbt.simulation` |
| Linux | `~/.config/shauna.fbt.simulation` | `~/.local/share/shauna.fbt.simulation` |

The ones you are most likely to change:

| Option | What it does |
|---|---|
| `height_cm` | Your height. Without it, it is a guess |
| `posture` | `automatic`, or always the same one |
| `poses` | The pose for each posture |
| `trackers` | Which trackers SteamVR sees |
| `hip_motion` | How much the hips move with the head |
| `body_smoothing` | Smoothing when sitting, lying down and turning. Higher arrives later |
| `leg_smoothing` | Smoothing of the legs when your hands move them |
| `vrchat_calibration` | Pulling the triggers for you when VRChat calibrates |
| `calibration_sound` | Two clicks when a calibration is done |
| `legs_by_hand` | Moving the legs with your hands. On by default |
| `hands_with_legs` | Your avatar's hands also move meanwhile. Off by default: they stay still |
| `simple_mode` | Only the headset and the hands in Roblox, Minecraft or both. Off by default |
| `space_drag` | Moving the world with your hand. Off by default |
| `buttons` | The controller buttons for both |
| `prediction_ms` | How far ahead of you the body goes, so that it is not late |

If something is misspelled, the previous settings are still used and `log.txt` says what is wrong.

If something does not work, **More → Save diagnostics** saves a file with the settings and the logs, to send it to whoever helps you. On Windows it is left on the desktop, and on Linux next to `log.txt`. It is not sent by itself, and the name of your account is not in it.

## Poses and animations

<p align="center">
  <img src="media/creator.gif" alt="Making an animation in the pose creator: dragging a foot, adding a frame, playing it and sharing it" width="880">
</p>

The [pose creator](https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html) runs in the browser, on a computer or a phone. **Share** copies a message that is ready for Discord, with a code that starts with `FBT1-`.

To use a pose, choose one of these:

- Copy the message and press **Paste a pose** in the window of the menu.
- Paste its code in `poses`, inside `settings.json`:

  ```jsonc
  "poses": {
      "chair": "FBT1-…"
  }
  ```

- Save the file, or a `.txt` with the message, in the `poses` folder next to `settings.json`. Then write its name in `poses`.

On all fours the knees stay on the floor, so only the hips and the feet follow a custom pose.

## Controller buttons

<p align="center">
  <img src="media/controllers.png" alt="The page of the controllers: a Quest 3 controller with the trigger and the stick marked, and the combination written next to it" width="720">
</p>

To move a leg, **pull the trigger and push the stick in** on that side: the controller vibrates and the leg follows your hand. Do the same again to let it go. Meanwhile, your avatar's hand stays still; if you want it to move too, turn on **Move your hands too** in **Controllers**.

**Controllers** is where you choose other buttons, by pressing them on the drawing or below it. Several can be combined, and you decide whether they **toggle** (once to start and once more to let go) or are **held**: the leg lets go when you release the buttons, and one of them is enough to go on. With SteamVR open, the button that you press lights up in the drawing, and if something fails it says what. It works with the controllers of Quest, Index, HP Reverb and Windows Mixed Reality; with others, assign them first in SteamVR, in **Settings → Controllers → Manage Controller Bindings → FBT Simulation**.

The game also gets those buttons. If the gesture of a hand stays locked in VRChat, choose a combination without the stick.

## Bed mode

To lie in your bed while your avatar lies on the floor of the game, turn on **Bed mode** in **Home** and set **Height of the bed**: from the floor to where you lie, from 5 to 150 cm. It is off until you turn it on, and it never turns on or off by itself.

The floor of the game goes up to your bed, smoothly, and it goes back when you turn it off. It also works with [space drag](#space-drag). Nothing is saved in SteamVR: if you close it, the room is as it was.

## Simple mode

To play Roblox or Minecraft with only the headset and the hands, turn on **Simple mode** in **Home** and choose **Roblox**, **Minecraft** or **Both**. It is off until you turn it on.

While one of those games is open in SteamVR, all the trackers are disconnected, and the buttons for the legs and for space drag are only for the game. When you leave it, or turn the simple mode off, they come back by themselves. Nothing changes in VRChat or in any other game.

The games are recognized by their program. The one of Minecraft is Java, so another VR game made with Java counts as Minecraft.

## Space drag

It is off until you turn it on in the menu, in **Controllers → Move the world**. Then:

- **Push the right stick in, hold it and pull** to move the world, also up and down.
- **Push the left stick in** to put everything back.

The buttons are changed in the same page.

Nothing is saved in SteamVR: when you turn it off or close SteamVR, the room is as it was. The walls of your play area stay where the real ones are.

## For other programs

While SteamVR is open, a program of the same computer can see what the body does and change the settings. It is how the menu works. The driver writes `connection.json` next to `log.txt`:

```json
{"key": "…", "url": "http://127.0.0.1:41234/v1/"}
```

Add `Authorization: Bearer <key>` to every request. The port and the key change each time SteamVR opens. Nothing outside this computer can connect, and a web page cannot either without the key.

| Request | What it does |
|---|---|
| `GET state` | Posture, height, floor, headset, controllers, their buttons, which legs follow a hand and if the simple mode is acting. `calibrations` goes up each time it calibrates |
| `GET settings` | The settings, with the names of `settings.json` |
| `PATCH settings` | Changes only what you send, like `{"height_cm": 165}`. It is saved in `settings.json` |
| `GET poses` | The names of the poses for each posture, and the chosen one |
| `POST poses` | Adds a pose: its code, or the content of its file |
| `POST calibrate` | Calibrates now. You have to be standing up straight |

If something is wrong, the answer has an `error` that explains it. To turn all of this off, write `"local_connection": false` in `advanced`.

## Build

You need CMake 3.25 and a compiler with C++23, and on Linux also the X11 headers (`libx11-dev`). Everything else is in `third_party`.

```sh
cmake -B build
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The folder of the driver is `build/shauna_fbt_simulation`, and on Windows the installer is in `build/setup`. It is tested with GCC 16 on Linux. The tests write their results in Spanish.

On Linux, build it on the same computer that will use it, or on one with an older system: the driver needs a version of glibc at least as new as the one it was built with.

The website is in `docs` and has nothing to build. To see it, run `python3 -m http.server --directory docs`.

## Good to know

- A separate program reads the buttons and makes the controllers vibrate. It also looks at which game is open, for the simple mode. If you turn off moving the legs with your hands, space drag, the bed mode and the simple mode, it is not even open.
- To keep a hand still, the driver changes inside SteamVR the position that the program of your controllers gives. If it cannot, the leg moves anyway and `log.txt` says so.
- It works with any headset and controllers that use SteamVR, and adapts when you change them. If yours are not known, the hands may be a couple of centimeters off, and `log.txt` has a line with what is needed to add them.
- If the hands do not match yours, there is a setting for the grip, `advanced.grip`.
- It does not work with WiVRn, which does not use SteamVR.
- When a pose crosses the legs from one side to the other while sitting on the floor, the feet can jump about 4 cm.
- The folder of the driver is `shauna_fbt_simulation` instead of `shauna.fbt.simulation`, the name used everywhere else: SteamVR does not say if it accepts dots there.
- SteamVR may ask you to give the chest tracker its role by hand, in **Settings → Controllers → Manage Trackers**.

## License

[GPL-3.0](LICENSE). The licenses of the libraries are in their folders, inside `third_party`.
