<p align="center">
  <img src="media/banner-es.png" alt="FBT Simulation: trackers de cuerpo para SteamVR, sin ponerte ninguno" width="100%">
</p>

<p align="center">
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/"><b>Página web</b></a> ·
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/#trailer"><b>Tráiler</b></a> ·
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html"><b>Creador de poses</b></a> ·
  <a href="#instalar"><b>Instalar</b></a> ·
  <a href="README.md"><b>English</b></a>
</p>

<p align="center">
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/#download"><img src="media/download-es.png" alt="Descargar para Windows" height="44"></a>&nbsp;
  <a href="https://ko-fi.com/shaunaayala"><img src="media/kofi-es.png" alt="Apóyame en Ko-fi" height="44"></a>
</p>

**Feetless Body Tracking Simulation** es un driver de SteamVR que calcula dónde está tu cuerpo a partir del visor y los dos mandos, y se lo da a los juegos como ocho trackers: cadera, pecho, rodillas, pies y codos.

<p align="center">
  <img src="media/demo-es.gif" alt="A la izquierda, un visor y dos mandos que se mueven. A la derecha, el cuerpo y los trackers calculados con ellos: de pie, en una silla, en el suelo y acostándose" width="880">
</p>

> [!IMPORTANT]
> Es una versión temprana. Pasa sus propias pruebas, incluida una que carga el driver con un sustituto de SteamVR. La primera versión se usó una vez con un visor real, en Windows, y falló al calibrar. Está corregido, pero esta versión todavía no se ha usado con un visor real.

## Qué hace

- **Reconoce tu postura.** De pie, en cuclillas, en una silla, en el suelo, boca arriba, boca abajo, de lado y a cuatro patas.
- **Da pasos.** Los pies se quedan apoyados y dan un paso cuando caminas o giras.
- **Te deja elegir cómo te sientas y te acuestas.** Trae 42 poses y puedes hacer las tuyas.
- **Encuentra el suelo.** Al ponerte en T unos segundos se corrige su altura.
- **Tiene un [menú](#menú)** dentro de SteamVR y en una ventana.
- **Mueve las piernas con las manos,** con [los botones que elijas](#botones-de-los-mandos).
- **Mueve el mundo con la mano,** si activas el [space drag](#space-drag).
- **Se acuesta en tu cama,** si activas el [modo cama](#modo-cama).
- **Se aparta en Roblox y Minecraft,** si activas el [modo simple](#modo-simple).
- **Habla español e inglés.**

No puede ver tus piernas: lo que ves en el juego no siempre coincidirá con tu cuerpo real.

## Instalar

**Windows.** Descarga `FBT-Simulation-Setup.exe` de [Releases](https://github.com/ShaunaAyala/Feetless-Body-Tracking-Simulation/releases), ábrelo y pulsa **Instalar**. No pide permisos de administrador.

No está firmado, así que Windows puede decir que no conoce el programa y algún antivirus puede avisar. Cada versión lleva el SHA-256 de sus archivos. Mira el del tuyo con `Get-FileHash FBT-Simulation-Setup.exe`, en PowerShell. Si es el mismo: **Más información → Ejecutar de todas formas**. Si no lo es, no lo abras.

**Linux.** Descarga `shauna_fbt_simulation-linux.zip` de la misma página, o [compílalo](#compilar). Cierra SteamVR y copia la carpeta `shauna_fbt_simulation` dentro de `~/.local/share/Steam/steamapps/common/SteamVR/drivers`.

Después:

1. Abre SteamVR. Aparecen ocho trackers, y se cierran con él. Si no salen, activa `shauna_fbt_simulation` en **Ajustes → Inicio/Apagado → Administrar complementos**.
2. Abre el [menú](#menú) y pon tu estatura.
3. Ponte de pie con los brazos en cruz durante 2,5 segundos, hasta oír dos clics.
4. Si juegas a VRChat, [prepáralo una vez](#vrchat). En otros juegos, calibra como con cualquier otro tracker.

No lo uses a la vez que otro programa que simule trackers, o los tendrás todos repetidos.

## VRChat

Con VRChat cerrado, pulsa **Preparar VRChat** en el [menú](#menú). Después basta con darle a **Calibrate FBT** dentro del juego: el cuerpo se pone recto, los gatillos se aprietan solos y suenan dos clics.

El botón activa OSC, One Handed Calibration, Logging e IK Debug Logging, y no cambia nada más. Si VRChat está abierto, espera a que lo cierres. Solo aparece si falta alguna. En Linux hay que activarlas a mano, en los ajustes de VRChat.

Los gatillos se envían por OSC al puerto 9000 de este mismo PC, y solo mientras VRChat calibra. Si no responde, aprieta tú los dos.

## Menú

<p align="center">
  <img src="media/menu-es.png" alt="El menú: a la izquierda el cuerpo con sus trackers, y a la derecha un interruptor para cada uno" width="720">
</p>

- **En SteamVR:** abre el panel y elige la zapatilla en la barra de abajo.
- **En el escritorio:** abre **FBT Simulation** desde el menú Inicio. En Linux es `bin/linux64/shauna_fbt_simulation_menu`, en la carpeta del driver.

El botón de encendido, arriba, apaga o enciende todos los trackers a la vez.

Debajo del cuerpo está el visor detectado, y si falta algún mando. Con cable, Virtual Desktop o ALVR, SteamVR no siempre sabe qué Quest es: puedes decirle cuál en **Más**.

Los cambios se aplican al momento. Con SteamVR cerrado, se guardan para la próxima vez.

Al abrir la ventana se pregunta a GitHub si hay una versión más nueva, y no se envía nada más. Si la hay, te pregunta antes de actualizar. Se puede apagar en **Más**.

Para desinstalarlo en Windows, usa la lista de aplicaciones instaladas. Tus ajustes y tus poses se quedan.

**Discord:** mientras SteamVR está abierto, tu perfil de Discord enseña FBT Simulation con tu visor y el tiempo, nunca tu postura. Apágalo en **Más → Mostrar en Discord**.

## Ajustes

Todo lo del menú, y algo más, está en `settings.json`. Se crea la primera vez, con cada opción explicada dentro.

| | Ajustes y poses | Registro |
|---|---|---|
| Windows | `%APPDATA%\shauna.fbt.simulation` | `%LOCALAPPDATA%\shauna.fbt.simulation` |
| Linux | `~/.config/shauna.fbt.simulation` | `~/.local/share/shauna.fbt.simulation` |

Los que es más probable que cambies:

| Opción | Qué hace |
|---|---|
| `height_cm` | Tu estatura. Sin ella se calcula a ojo |
| `posture` | `automatic`, o siempre la misma |
| `poses` | La pose de cada postura |
| `trackers` | Qué trackers ve SteamVR |
| `hip_motion` | Cuánto se mueve la cadera con la cabeza |
| `body_smoothing` | Suavizado al sentarse, acostarse y girar. Más alto llega más tarde |
| `leg_smoothing` | Suavizado de las piernas al moverlas con las manos |
| `vrchat_calibration` | Apretar los gatillos por ti al calibrar VRChat |
| `calibration_sound` | Dos clics al terminar de calibrar |
| `legs_by_hand` | Mover las piernas con las manos. Encendido por defecto |
| `hands_with_legs` | Las manos de tu avatar también se mueven mientras tanto. Apagado por defecto: se quedan quietas |
| `simple_mode` | Solo casco y manos en Roblox, Minecraft o los dos. Apagado por defecto |
| `space_drag` | Mover el mundo con la mano. Apagado por defecto |
| `buttons` | Los botones de los mandos para las dos cosas |
| `prediction_ms` | Cuánto se adelanta el cuerpo, para no llegar tarde |

Si hay algo mal escrito, se siguen usando los ajustes anteriores y `log.txt` dice qué falla.

Si algo no funciona, **Más → Guardar diagnóstico** guarda un archivo con los ajustes y los registros, para enviarlo a quien te ayude. En Windows se queda en el escritorio, y en Linux al lado de `log.txt`. No se envía solo ni lleva el nombre de tu cuenta.

## Poses y animaciones

<p align="center">
  <img src="media/creator-es.gif" alt="Una animación hecha en el creador de poses: se arrastra un pie, se añade un fotograma, se reproduce y se comparte" width="880">
</p>

El [creador de poses](https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html) funciona en el navegador, en ordenador o en móvil. **Compartir** copia un mensaje listo para Discord, con un código que empieza por `FBT1-`.

Para usar una pose, elige una de estas formas:

- Copia el mensaje y pulsa **Pegar una pose** en la ventana del menú.
- Pega su código en `poses`, dentro de `settings.json`:

  ```jsonc
  "poses": {
      "chair": "FBT1-…"
  }
  ```

- Guarda el archivo, o un `.txt` con el mensaje, en la carpeta `poses`, al lado de `settings.json`. Después escribe su nombre en `poses`.

A cuatro patas las rodillas se quedan en el suelo, así que solo la cadera y los pies siguen una pose propia.

## Botones de los mandos

<p align="center">
  <img src="media/controllers-es.png" alt="La página de los mandos: un mando de Quest 3 con el gatillo y el stick marcados, y al lado la combinación escrita" width="720">
</p>

Para mover una pierna, **aprieta el gatillo y hunde el stick** de ese lado: el mando vibra y la pierna sigue tu mano. Haz lo mismo otra vez para soltarla. Mientras tanto, la mano de tu avatar se queda quieta; si quieres que se mueva también, activa **Mover también las manos** en **Mandos**.

En **Mandos** se eligen otros botones, tocándolos en el dibujo o debajo. Se pueden combinar varios, y decidir si se **alternan** (una vez para empezar y otra para soltar) o se **mantienen**: la pierna se suelta al dejar los botones, y para seguir basta con uno. Con SteamVR abierto, el botón que aprietas se marca en el dibujo, y si algo falla dice qué. Funciona con los mandos de Quest, Index, HP Reverb y Windows Mixed Reality; con otros, asígnalos antes en SteamVR, en **Ajustes → Mandos → Administrar asignaciones de mandos → FBT Simulation**.

El juego también recibe esos botones. Si el gesto de una mano se queda bloqueado en VRChat, elige una combinación sin el stick.

## Modo cama

Para acostarte en tu cama y que tu avatar quede acostado en el suelo del juego, activa **Modo cama** en **Inicio** y pon **Altura de la cama**: del suelo a donde te acuestas, de 5 a 150 cm. Está apagado hasta que lo actives, y nunca se enciende ni se apaga solo.

El suelo del juego sube hasta tu cama, poco a poco, y vuelve al apagarlo. También funciona con el [space drag](#space-drag). No guarda nada en SteamVR: si lo cierras, la sala queda como estaba.

## Modo simple

Para jugar a Roblox o a Minecraft solo con el casco y las manos, activa **Modo simple** en **Inicio** y elige **Roblox**, **Minecraft** o **Los dos**. Está apagado hasta que lo actives.

Mientras uno de esos juegos está abierto en SteamVR, todos los trackers se desconectan, y los botones de las piernas y del space drag son solo del juego. Al salir, o al quitar el modo simple, vuelven solos. En VRChat y en los demás juegos no cambia nada.

Los juegos se reconocen por su programa. El de Minecraft es Java, así que otro juego de VR hecho con Java cuenta como Minecraft.

## Space drag

Está apagado hasta que lo actives en el menú, en **Mandos → Mover el mundo**. Entonces:

- **Hunde el stick derecho, mantenlo y tira** para mover el mundo, también hacia arriba y hacia abajo.
- **Hunde el stick izquierdo** para dejarlo todo en su sitio.

Los botones se cambian en la misma página.

No se guarda nada en SteamVR: al apagarlo o cerrar SteamVR, la sala queda como estaba. Las paredes de tu zona de juego siguen donde están las de verdad.

## Para otros programas

Con SteamVR abierto, un programa de este mismo PC puede ver qué hace el cuerpo y cambiar los ajustes. Así funciona el menú. El driver escribe `connection.json` al lado de `log.txt`:

```json
{"key": "…", "url": "http://127.0.0.1:41234/v1/"}
```

Añade `Authorization: Bearer <key>` a cada petición. El puerto y la clave cambian cada vez que se abre SteamVR. Nadie puede conectarse desde fuera de este PC, y una página web tampoco sin la clave.

| Petición | Qué hace |
|---|---|
| `GET state` | Postura, estatura, suelo, visor, mandos, sus botones, qué piernas siguen una mano y si el modo simple está actuando. `calibrations` sube cada vez que calibra |
| `GET settings` | Los ajustes, con los nombres de `settings.json` |
| `PATCH settings` | Cambia solo lo que envíes, como `{"height_cm": 165}`. Se guarda en `settings.json` |
| `GET poses` | Los nombres de las poses de cada postura y la elegida |
| `POST poses` | Añade una pose: su código o el contenido de su archivo |
| `POST calibrate` | Calibra ahora. Tienes que estar de pie y sin encorvarte |

Si algo está mal, la respuesta lleva un `error` que lo explica. Para apagar todo esto, escribe `"local_connection": false` en `advanced`.

## Compilar

Hace falta CMake 3.25 y un compilador con C++23, y en Linux también las cabeceras de X11 (`libx11-dev`). Todo lo demás está en `third_party`.

```sh
cmake -B build
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

La carpeta del driver es `build/shauna_fbt_simulation`, y en Windows el instalador está en `build/setup`. Está probado con GCC 16 en Linux.

En Linux, compílalo en el mismo ordenador donde lo vas a usar, o en uno con un sistema más antiguo: el driver necesita una versión de glibc igual o más nueva que la que había al compilarlo.

La web está en `docs` y no hay que compilarla. Para verla, usa `python3 -m http.server --directory docs`.

## Conviene saber

- Un programa aparte lee los botones y hace vibrar los mandos. También mira qué juego está abierto, para el modo simple. Si apagas las piernas con las manos, el space drag, el modo cama y el modo simple, ni siquiera se abre.
- Para dejar quieta una mano, el driver cambia dentro de SteamVR la posición que da el programa de tus mandos. Si no puede, la pierna se mueve igual y `log.txt` lo dice.
- Funciona con cualquier visor y mandos que usen SteamVR, y se adapta al cambiarlos. Si los tuyos no se conocen, las manos pueden quedar a un par de centímetros, y `log.txt` lleva una línea con lo que hace falta para añadirlos.
- Si las manos no coinciden con las tuyas, hay un ajuste para el agarre, `advanced.grip`.
- Con WiVRn no funciona, porque no usa SteamVR.
- Si una pose cruza las piernas de un lado a otro sentado en el suelo, los pies pueden dar un salto de unos 4 cm.
- La carpeta del driver es `shauna_fbt_simulation` y no `shauna.fbt.simulation`, el nombre que se usa en todo lo demás: SteamVR no dice si admite puntos ahí.
- Puede que SteamVR te pida dar a mano su papel al tracker del pecho, en **Ajustes → Mandos → Administrar trackers**.

## Licencia

[GPL-3.0](LICENSE). Las licencias de las bibliotecas están en sus carpetas, dentro de `third_party`.
