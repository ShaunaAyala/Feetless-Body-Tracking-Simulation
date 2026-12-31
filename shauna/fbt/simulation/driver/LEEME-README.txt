FEETLESS BODY TRACKING SIMULATION (FBT SIMULATION)
==================================================

ESPAÑOL
-------
Simula trackers de cuerpo completo en SteamVR con solo el visor y los dos mandos.
Es una versión de prueba: si estás leyendo esto, seguramente seas de las primeras personas en usarla.

Instalar
 1. Cierra SteamVR.
 2. Copia la carpeta «shauna_fbt_simulation» entera (la que contiene este archivo) dentro de
    C:\Program Files (x86)\Steam\steamapps\common\SteamVR\drivers\
    Tiene que quedar ...\SteamVR\drivers\shauna_fbt_simulation\driver.vrdrivermanifest
 3. Si usas Standable u otro programa de trackers simulados, desactívalo en SteamVR: Ajustes > Inicio/Apagado >
    Administrar complementos. Con los dos a la vez hay trackers repetidos.
 4. Abre SteamVR. Tienen que aparecer 8 trackers. Si no, mira en «Administrar complementos» que «shauna_fbt_simulation» esté activado.

Ajustar
 1. Pulsa Windows+R, escribe  %APPDATA%\shauna.fbt.simulation  y abre «settings.json» con el Bloc de notas.
 2. Pon tu estatura en «height_cm» y guarda. Se aplica en un segundo, sin cerrar SteamVR.
 3. Ponte de pie con los brazos en cruz durante 2,5 segundos: así se corrige la altura del suelo.
 4. En VRChat, calibra como con cualquier tracker.

Poses y animaciones
 1. Hazlas en  https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html
    o copia un código que empiece por FBT1- de Discord.
 2. Pega el código en «poses», dentro de «settings.json», en la postura que le toca. O guarda el mensaje como archivo .txt en la
    carpeta «poses», al lado de «settings.json», y escribe en «poses» el nombre de la pose.

Space drag (mover el mundo con la mano): está apagado
 1. Para activarlo, escribe "enabled": true en «space_drag», dentro de «settings.json».
 2. Hunde el stick derecho, mantenlo y tira. El stick izquierdo lo deja todo en su sitio. El juego también nota esos botones.
 3. Se cambian en SteamVR: Ajustes > Mandos > Administrar asignaciones de mandos > FBT Space Drag.

Qué mirar en la prueba
 - De pie: ¿los pies tocan el suelo y la cintura está a su altura?
 - Al girarte, agacharte, sentarte en una silla, sentarte en el suelo y acostarte: ¿el cuerpo hace lo mismo que tú?
 - ¿Los codos están en su sitio? Si no, puede ser la pose de agarre de tus mandos.
 - ¿Va suave, o tiembla o llega tarde?
 - Con el space drag activado: ¿el mundo sigue a la mano, el cuerpo se mueve contigo y el stick izquierdo lo deja como estaba?

Si algo falla
 Manda el archivo «log.txt» de %LOCALAPPDATA%\shauna.fbt.simulation y di qué visor usas y cómo se conecta (cable, Virtual Desktop,
 Steam Link...). Si falla el space drag, manda también «log-space-drag.txt». Ahí está lo que ha detectado: visor, mandos,
 altura del suelo y posturas. No lleva tu nombre de usuario.

Quitar
 Cierra SteamVR y borra la carpeta que copiaste. Los ajustes están en las dos carpetas de arriba, por si también quieres borrarlos.


ENGLISH
-------
It simulates full body trackers in SteamVR with only the headset and both controllers.
This is a test version: if you are reading this, you are probably one of the first people to use it.

Install
 1. Close SteamVR.
 2. Copy the whole "shauna_fbt_simulation" folder (the one that contains this file) into
    C:\Program Files (x86)\Steam\steamapps\common\SteamVR\drivers\
    The result has to be ...\SteamVR\drivers\shauna_fbt_simulation\driver.vrdrivermanifest
 3. If you use Standable or any other program that simulates trackers, disable it in SteamVR: Settings > Startup/Shutdown >
    Manage Add-ons. With both of them there are repeated trackers.
 4. Open SteamVR. 8 trackers should appear. If they do not, check in "Manage Add-ons" that "shauna_fbt_simulation" is on.

Set it up
 1. Press Windows+R, type  %APPDATA%\shauna.fbt.simulation  and open "settings.json" with Notepad.
 2. Write your height in "height_cm" and save. It is applied in one second, without closing SteamVR.
 3. Stand with your arms out to the sides for 2.5 seconds: this corrects the height of the floor.
 4. In VRChat, calibrate as with any other tracker.

Poses and animations
 1. Make them at  https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html
    or copy a code that starts with FBT1- from Discord.
 2. Paste the code in "poses", inside "settings.json", in its posture. Or save the message as a .txt file in the "poses"
    folder, next to "settings.json", and write the name of the pose in "poses".

Space drag (moving the world with your hand): it is off
 1. To turn it on, write "enabled": true in "space_drag", inside "settings.json".
 2. Push the right stick in, hold it and pull. The left stick puts everything back. The game notices those buttons too.
 3. They are changed in SteamVR: Settings > Controllers > Manage Controller Bindings > FBT Space Drag.

What to look at
 - Standing: do the feet touch the floor, and is the waist at the right height?
 - When you turn, crouch, sit on a chair, sit on the floor and lie down: does the body do the same as you?
 - Are the elbows in their place? If not, it may be the grip pose of your controllers.
 - Is it smooth, or does it shake or arrive late?
 - With space drag on: does the world follow your hand, does the body move with you, and does the left stick put it back?

If something fails
 Send the file "log.txt" from %LOCALAPPDATA%\shauna.fbt.simulation and say which headset you use and how it is connected (cable,
 Virtual Desktop, Steam Link...). If space drag fails, send "log-space-drag.txt" too. It has what was detected: headset,
 controllers, height of the floor and postures. Your user name is not there.

Uninstall
 Close SteamVR and delete the folder that you copied. The settings are in both folders above, if you want to delete them too.


Licencia / License: GPL-3.0-or-later, sin ninguna garantía / without any warranty. LICENSE.txt, licenses/
