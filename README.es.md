<p align="center">
  <img src="media/banner-es.png" alt="FBT Simulation: trackers de cuerpo para SteamVR, sin ponerte ninguno" width="100%">
</p>

<p align="center">
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/"><b>Página web</b></a> ·
  <a href="https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html"><b>Creador de poses</b></a> ·
  <a href="#instalar"><b>Instalar</b></a> ·
  <a href="README.md"><b>English</b></a>
</p>

**Feetless Body Tracking Simulation** es un driver de SteamVR que calcula dónde está tu cuerpo a partir del visor y los dos mandos, y se lo da a los juegos como ocho trackers: cadera, pecho, rodillas, pies y codos.

<p align="center">
  <img src="media/demo-es.gif" alt="A la izquierda, un visor y dos mandos que se mueven. A la derecha, el cuerpo y los trackers calculados con ellos: de pie, en una silla, en el suelo y acostándose" width="880">
</p>

> [!IMPORTANT]
> Es una versión temprana. Pasa sus propias pruebas en Linux, incluida una que carga el driver con un sustituto de SteamVR. Todavía no se ha usado con un visor real, y la versión de Windows no se ha probado.

## Qué hace

- **Reconoce tu postura.** De pie, en cuclillas, en una silla, en el suelo, boca arriba, boca abajo, de lado y a cuatro patas.
- **Da pasos.** Los pies se quedan apoyados y dan un paso cuando caminas o giras.
- **Te deja elegir cómo te sientas y te acuestas.** Trae 37 poses y puedes hacer las tuyas.
- **Encuentra el suelo.** Al ponerte en T unos segundos se corrige su altura.
- **Mueve el mundo con la mano,** si activas el [space drag](#space-drag).
- **Habla español e inglés.**

No puede ver tus piernas: lo que ves en el juego no siempre coincidirá con tu cuerpo real.

## Instalar

Todavía no hay descarga. Mientras tanto, [compílalo](#compilar) primero.

1. Cierra SteamVR.
2. Copia la carpeta `shauna_fbt_simulation` dentro de la carpeta `drivers` de SteamVR:

   | | |
   |---|---|
   | Windows | `C:\Program Files (x86)\Steam\steamapps\common\SteamVR\drivers` |
   | Linux | `~/.local/share/Steam/steamapps/common/SteamVR/drivers` |

3. Abre SteamVR. Aparecen ocho trackers. Si no salen, activa `shauna_fbt_simulation` en **Ajustes → Inicio/Apagado → Administrar complementos**.
4. Escribe tu estatura en `settings.json` y guarda. Se aplica en un segundo, con SteamVR abierto.
5. Ponte de pie con los brazos en cruz durante 2,5 segundos. Después calibra en tu juego como con cualquier otro tracker.

No lo uses a la vez que otro programa que simule trackers, o los tendrás todos repetidos.

## Ajustes

`settings.json` se crea la primera vez, con cada opción explicada dentro.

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
| `space_drag` | Mover el mundo con la mano. Apagado por defecto |
| `prediction_ms` | Cuánto se adelanta el cuerpo, para no llegar tarde |

Si hay algo mal escrito, se siguen usando los ajustes anteriores y `log.txt` dice qué falla.

## Poses y animaciones

<p align="center">
  <img src="media/creator-es.gif" alt="Una animación hecha en el creador de poses: se arrastra un pie, se añade un fotograma, se reproduce y se comparte" width="880">
</p>

El [creador de poses](https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html) funciona en el navegador, en ordenador o en móvil. **Compartir** copia un mensaje listo para Discord, con un código que empieza por `FBT1-`.

Para usar una pose, elige una de estas formas:

- Pega su código en `poses`, dentro de `settings.json`:

  ```jsonc
  "poses": {
      "chair": "FBT1-…"
  }
  ```

- Guarda el archivo, o un `.txt` con el mensaje, en la carpeta `poses`, al lado de `settings.json`. Después escribe su nombre en `poses`.

A cuatro patas las rodillas se quedan en el suelo, así que solo la cadera y los pies siguen una pose propia.

## Space drag

Está apagado hasta que escribas `"enabled": true` en `space_drag`, dentro de `settings.json`. Entonces:

- **Hunde el stick derecho, mantenlo y tira** para mover el mundo, también hacia arriba y hacia abajo.
- **Hunde el stick izquierdo** para dejarlo todo en su sitio.

El juego también nota esos botones. Puedes elegir otros en SteamVR, en **Ajustes → Mandos → Administrar asignaciones de mandos → FBT Space Drag**. Los mandos sin sticks no tienen botones para esto hasta que los elijas ahí.

No se guarda nada en SteamVR: al apagarlo o cerrar SteamVR, la sala queda como estaba. Las paredes de tu zona de juego siguen donde están las de verdad.

## Para otros programas

Con SteamVR abierto, un programa de este mismo PC puede ver qué hace el cuerpo y cambiar los ajustes. Así funciona un menú. El driver escribe `connection.json` al lado de `log.txt`:

```json
{"key": "…", "url": "http://127.0.0.1:41234/v1/"}
```

Añade `Authorization: Bearer <key>` a cada petición. El puerto y la clave cambian cada vez que se abre SteamVR. Nadie puede conectarse desde fuera de este PC, y una página web tampoco sin la clave.

| Petición | Qué hace |
|---|---|
| `GET state` | Postura, estatura, suelo, visor y mandos. `calibrations` sube cada vez que calibra |
| `GET settings` | Los ajustes, con los nombres de `settings.json` |
| `PATCH settings` | Cambia solo lo que envíes, como `{"height_cm": 165}`. Se guarda en `settings.json` |
| `GET poses` | Los nombres de las poses de cada postura y la elegida |
| `POST poses` | Añade una pose: su código o el contenido de su archivo |
| `POST calibrate` | Calibra ahora. Tienes que estar de pie y sin encorvarte |

Si algo está mal, la respuesta lleva un `error` que lo explica. Para apagar todo esto, escribe `"local_connection": false` en `advanced`.

## Compilar

Hace falta CMake 3.25 y un compilador con C++23. Todo lo demás está en `third_party`.

```sh
cmake -B build
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

La carpeta que hay que copiar es `build/shauna_fbt_simulation`. Está probado con GCC 16 en Linux.

En Linux, compílalo en el mismo ordenador donde lo vas a usar, o en uno con un sistema más antiguo: el driver necesita una versión de glibc igual o más nueva que la que había al compilarlo.

La web está en `docs` y no hay que compilarla. Para verla, usa `python3 -m http.server --directory docs`.

## Conviene saber

- Solo el space drag lee botones y hace vibrar tus mandos. Mientras está apagado, su programa ni siquiera se abre.
- La posición de las manos depende del mando. Si las tuyas no coinciden, hay un ajuste para el agarre, `advanced.grip`.
- Si una pose cruza las piernas de un lado a otro sentado en el suelo, los pies pueden dar un salto de unos 2 cm.
- La carpeta del driver es `shauna_fbt_simulation` y no `shauna.fbt.simulation`, el nombre que se usa en todo lo demás: SteamVR no dice si admite puntos ahí.
- Puede que SteamVR te pida dar a mano su papel al tracker del pecho, en **Ajustes → Mandos → Administrar trackers**.

## Licencia

[GPL-3.0](LICENSE). Las licencias de las bibliotecas están en sus carpetas, dentro de `third_party`.
