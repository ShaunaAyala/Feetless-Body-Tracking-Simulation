<p align="center">
  <img src="media/banner.png" alt="FBT Simulation: body trackers for SteamVR, without wearing any" width="100%">
</p>

<p align="center">
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/"><b>Website</b></a> ·
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html"><b>Pose creator</b></a> ·
  <a href="#install"><b>Install</b></a> ·
  <a href="README.es.md"><b>Español</b></a>
</p>

**Feetless Body Tracking Simulation** is a SteamVR driver that works out where your body is from your headset and both controllers, and gives it to games as eight trackers: hips, chest, knees, feet and elbows.

<p align="center">
  <img src="media/demo.gif" alt="On the left, a headset and two controllers moving. On the right, the body and trackers worked out from them: standing, on a chair, on the floor and lying down" width="880">
</p>

> [!IMPORTANT]
> This is an early version. It passes its own tests on Linux, including one that loads the driver through a stand-in for SteamVR. It has not been used yet with a real headset, and the Windows version has not been tried.

## What it does

- **Notices your posture.** Standing, crouching, on a chair, on the floor, on your back, front or side, and on all fours.
- **Takes steps.** The feet stay planted and step when you walk or turn.
- **Lets you choose how you sit and lie down.** 37 poses are included, and you can make your own.
- **Finds the floor.** Standing in a T-pose for a few seconds corrects its height.
- **Moves the world with your hand,** if you turn on [space drag](#space-drag).
- **Speaks English and Spanish.**

It cannot see your legs: what you see in the game will not always match your real body.

## Install

There is no download yet. Until there is one, [build it](#build) first.

1. Close SteamVR.
2. Copy the `shauna_fbt_simulation` folder into the `drivers` folder of SteamVR:

   | | |
   |---|---|
   | Windows | `C:\Program Files (x86)\Steam\steamapps\common\SteamVR\drivers` |
   | Linux | `~/.local/share/Steam/steamapps/common/SteamVR/drivers` |

3. Open SteamVR. Eight trackers show up. If they do not, turn on `shauna_fbt_simulation` in **Settings → Startup/Shutdown → Manage Add-ons**.
4. Write your height in `settings.json` and save. It is applied in a second, with SteamVR open.
5. Stand with your arms out to the sides for 2.5 seconds. Then calibrate in your game as you would with any other tracker.

Do not use it together with another program that simulates trackers, or you will have each one twice.

## Settings

`settings.json` is created the first time, with every option explained inside.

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
| `space_drag` | Moving the world with your hand. Off by default |
| `prediction_ms` | How far ahead of you the body goes, so that it is not late |

If something is misspelled, the previous settings are still used and `log.txt` says what is wrong.

## Poses and animations

<p align="center">
  <img src="media/creator.gif" alt="Making an animation in the pose creator: dragging a foot, adding a frame, playing it and sharing it" width="880">
</p>

The [pose creator](https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html) runs in the browser, on a computer or a phone. **Share** copies a message that is ready for Discord, with a code that starts with `FBT1-`.

To use a pose, choose one of these:

- Paste its code in `poses`, inside `settings.json`:

  ```jsonc
  "poses": {
      "chair": "FBT1-…"
  }
  ```

- Save the file, or a `.txt` with the message, in the `poses` folder next to `settings.json`. Then write its name in `poses`.

On all fours the knees stay on the floor, so only the hips and the feet follow a custom pose.

## Space drag

It is off until you write `"enabled": true` in `space_drag`, inside `settings.json`. Then:

- **Push the right stick in, hold it and pull** to move the world, also up and down.
- **Push the left stick in** to put everything back.

The game notices those buttons too. You can choose others in SteamVR, in **Settings → Controllers → Manage Controller Bindings → FBT Space Drag**. Controllers without sticks have no buttons for it until you choose them there.

Nothing is saved in SteamVR: when you turn it off or close SteamVR, the room is as it was. The walls of your play area stay where the real ones are.

## For other programs

While SteamVR is open, a program of the same computer can see what the body does and change the settings. It is how a menu works. The driver writes `connection.json` next to `log.txt`:

```json
{"key": "…", "url": "http://127.0.0.1:41234/v1/"}
```

Add `Authorization: Bearer <key>` to every request. The port and the key change each time SteamVR opens. Nothing outside this computer can connect, and a web page cannot either without the key.

| Request | What it does |
|---|---|
| `GET state` | Posture, height, floor, headset and controllers. `calibrations` goes up each time it calibrates |
| `GET settings` | The settings, with the names of `settings.json` |
| `PATCH settings` | Changes only what you send, like `{"height_cm": 165}`. It is saved in `settings.json` |
| `GET poses` | The names of the poses for each posture, and the chosen one |
| `POST poses` | Adds a pose: its code, or the content of its file |
| `POST calibrate` | Calibrates now. You have to be standing up straight |

If something is wrong, the answer has an `error` that explains it. To turn all of this off, write `"local_connection": false` in `advanced`.

## Build

You need CMake 3.25 and a compiler with C++23. Everything else is in `third_party`.

```sh
cmake -B build
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The folder to copy is `build/shauna_fbt_simulation`. It is tested with GCC 16 on Linux. The tests write their results in Spanish.

On Linux, build it on the same computer that will use it, or on one with an older system: the driver needs a version of glibc at least as new as the one it was built with.

The website is in `docs` and has nothing to build. To see it, run `python3 -m http.server --directory docs`.

## Good to know

- Only space drag reads buttons and makes your controllers vibrate. While it is off, its program is not even open.
- The position of the hands depends on the controller. If yours are off, there is a setting for the grip, `advanced.grip`.
- When a pose crosses the legs from one side to the other while sitting on the floor, the feet can jump about 2 cm.
- The folder of the driver is `shauna_fbt_simulation` instead of `shauna.fbt.simulation`, the name used everywhere else: SteamVR does not say if it accepts dots there.
- SteamVR may ask you to give the chest tracker its role by hand, in **Settings → Controllers → Manage Trackers**.

## License

[GPL-3.0](LICENSE). The licenses of the libraries are in their folders, inside `third_party`.
