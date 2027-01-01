FEETLESS BODY TRACKING SIMULATION (FBT SIMULATION)
==================================================

ESPAÑOL
-------
Simula trackers de cuerpo completo en SteamVR con solo el visor y los dos mandos.
Es una versión de prueba: si estás leyendo esto, seguramente seas de las primeras personas en usarla.

Instalar con FBT-Simulation-Setup.exe
 1. Ábrelo y pulsa «Instalar». Si Windows dice que no conoce el programa: «Más información» y «Ejecutar de todas formas».
    Sale porque no está firmado. No pide permisos de administrador.
 2. Si usas Standable u otro programa de trackers simulados, desactívalo en SteamVR: Ajustes > Inicio/Apagado >
    Administrar complementos. Con los dos a la vez hay trackers repetidos.
 3. Abre SteamVR. Tienen que aparecer 8 trackers. Si no, mira en «Administrar complementos» que «shauna_fbt_simulation» esté activado.

Pasar a una versión nueva: cierra SteamVR, abre el instalador nuevo y pulsa el botón. Tus ajustes y tus poses se quedan.

Instalar sin él
 1. Cierra SteamVR.
 2. Copia la carpeta «shauna_fbt_simulation» entera (la que contiene este archivo) dentro de
    C:\Program Files (x86)\Steam\steamapps\common\SteamVR\drivers\
    Tiene que quedar ...\SteamVR\drivers\shauna_fbt_simulation\driver.vrdrivermanifest

Ajustar
 1. Abre «FBT Simulation» en el menú Inicio, o su zapatilla en la barra de abajo de SteamVR.
 2. Pon tu estatura en «Cuerpo». Se aplica al momento.
 3. Con VRChat cerrado, pulsa «Preparar VRChat» en «Inicio». Solo hace falta una vez. Activa en VRChat OSC, One Handed Calibration,
    Logging e IK Debug Logging. Si ya están activados, el botón no aparece.
 4. En SteamVR, ponte de pie con los brazos en cruz durante 2,5 segundos, hasta oír dos clics: así se corrige la altura del suelo.
 5. En VRChat, dale a «Calibrate FBT» y espera de pie, mirando al frente: se calibra solo en un par de segundos y suenan dos clics.
    Si no lo hace, aprieta los dos gatillos.

Apagarlo un momento: el botón de encendido, arriba en el menú, quita todos los trackers a la vez. Otro toque los devuelve.

Poses y animaciones
 1. Hazlas en  https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html
    o copia un código que empiece por FBT1- de Discord.
 2. Copia el código, o el mensaje entero, y pulsa «Pegar una pose» en «Poses», en la ventana del menú.

Mover las piernas con las manos
 1. Aprieta el gatillo y, sin soltarlo, hunde el stick del mismo mando. El mando vibra y esa pierna sigue tu mano.
 2. Mientras tanto, la mano de tu avatar se queda quieta. Si quieres que se mueva también, activa «Mover también las manos» en
    «Mandos».
 3. Haz lo mismo otra vez para soltarla. Con «Mantener (hold)», en «Mandos», se suelta al dejar los botones: basta con
    seguir apretando uno de los dos.
 4. Los botones se cambian en esa misma página: tócalos en el dibujo del mando. El juego también los recibe. Si el gesto de una mano
    se queda bloqueado en VRChat, elige una combinación sin el stick.

Modo cama: está apagado
 - Actívalo en «Inicio» y pon la altura de tu cama: el suelo del juego sube hasta ella. Solo se enciende y se apaga a mano.

Modo simple (Roblox y Minecraft): está apagado
 1. Se activa en el menú, en «Inicio», y se elige Roblox, Minecraft o los dos.
 2. En esos juegos solo hay casco y manos: los trackers se desconectan y los botones son solo del juego.
 3. Al salir del juego, los trackers vuelven solos.

Space drag (mover el mundo con la mano): está apagado
 1. Se activa en el menú, en «Mandos», «Mover el mundo».
 2. Hunde el stick derecho, mantenlo y tira. El stick izquierdo lo deja todo en su sitio.
 3. Los botones se cambian ahí mismo.

Qué mirar en la prueba
 - ¿Suenan los dos clics al ponerte en T, y VRChat se calibra solo?
 - En el menú, debajo del cuerpo: ¿sale tu visor? Un Quest 3S puede salir como «Quest 3 / 3S»; dile cuál es en «Más».
 - Sentándote en el suelo: ¿la espalda queda natural y la cadera toca el suelo, sin que la barriga salga hacia delante?
 - De pie: ¿los pies tocan el suelo y la cintura está a su altura?
 - Al girarte, agacharte, sentarte en una silla, sentarte en el suelo y acostarte: ¿el cuerpo hace lo mismo que tú?
 - ¿Los codos están en su sitio? Si no, puede ser la pose de agarre de tus mandos.
 - ¿Va suave, o tiembla o llega tarde? En «Cuerpo» hay dos barras de suavizado: una para el cuerpo y otra para las piernas.
 - En «Mandos», con SteamVR abierto: ¿dice que los botones llegan, y se marca en el dibujo el que aprietas?
 - Gatillo y stick: ¿vibra el mando, y la pierna de ese lado sigue tu mano? ¿Se suelta al repetirlo?
 - Mientras mueves la pierna: ¿la mano de tu avatar se queda quieta, y vuelve a su sitio al soltar?
 - Con el modo simple activado, en Roblox o Minecraft: ¿desaparecen los trackers, y vuelven al salir?
 - Con el modo cama activado: ¿sube el suelo hasta la cama, queda el avatar acostado en el suelo y vuelve todo a su sitio al apagarlo?
 - Con el space drag activado: ¿el mundo sigue a la mano, el cuerpo se mueve contigo y el stick izquierdo lo deja como estaba?
 - El menú dentro de SteamVR: ¿se ve bien, no parpadea y los botones responden?

Si algo falla
 Con SteamVR abierto y justo después del fallo, abre el menú en el escritorio, ve a «Más» y pulsa «Guardar diagnóstico». Queda un archivo
 en tu escritorio: mándalo y di cómo se conecta tu visor (cable, Virtual Desktop, ALVR, Steam Link...). Lleva los ajustes y lo que se ha
 detectado: visor, mandos, botones, altura del suelo y posturas. No lleva tu nombre de usuario y no se envía solo.

Quitar
 En la lista de aplicaciones instaladas de Windows. Sin el instalador: cierra SteamVR y borra la carpeta que copiaste.
 Los ajustes se quedan en  %APPDATA%\shauna.fbt.simulation , por si también quieres borrarlos.


ENGLISH
-------
It simulates full body trackers in SteamVR with only the headset and both controllers.
This is a test version: if you are reading this, you are probably one of the first people to use it.

Install with FBT-Simulation-Setup.exe
 1. Open it and press "Install". If Windows says that it does not know the program: "More info" and "Run anyway".
    It says so because it is not signed. It does not ask for administrator permissions.
 2. If you use Standable or any other program that simulates trackers, disable it in SteamVR: Settings > Startup/Shutdown >
    Manage Add-ons. With both of them there are repeated trackers.
 3. Open SteamVR. 8 trackers should appear. If they do not, check in "Manage Add-ons" that "shauna_fbt_simulation" is on.

Moving to a newer version: close SteamVR, open the new installer and press the button. Your settings and poses stay.

Install without it
 1. Close SteamVR.
 2. Copy the whole "shauna_fbt_simulation" folder (the one that contains this file) into
    C:\Program Files (x86)\Steam\steamapps\common\SteamVR\drivers\
    The result has to be ...\SteamVR\drivers\shauna_fbt_simulation\driver.vrdrivermanifest

Set it up
 1. Open "FBT Simulation" in the Start menu, or its shoe in the bar at the bottom of SteamVR.
 2. Set your height in "Body". It is applied right away.
 3. With VRChat closed, press "Prepare VRChat" in "Home". It is only needed once. It turns on OSC, One Handed Calibration, Logging and
    IK Debug Logging in VRChat. If they are already on, the button is not there.
 4. In SteamVR, stand with your arms out to the sides for 2.5 seconds, until you hear two clicks: this corrects the height of the floor.
 5. In VRChat, press "Calibrate FBT" and wait standing, looking forward: it calibrates by itself in a couple of seconds, with two clicks.
    If it does not, pull both triggers.

Turning it off for a moment: the power button at the top of the menu removes all the trackers at once. Press it again to get them back.

Poses and animations
 1. Make them at  https://shaunaayala.github.io/Feetless-Body-Tracking-Simulation/create.html
    or copy a code that starts with FBT1- from Discord.
 2. Copy the code, or the whole message, and press "Paste a pose" in "Poses", in the window of the menu.

Moving the legs with your hands
 1. Pull the trigger and, without releasing it, push in the stick of the same controller. It vibrates, and that leg follows your hand.
 2. Meanwhile, your avatar's hand stays still. If you want it to move too, turn on "Move your hands too" in "Controllers".
 3. Do the same again to let it go. With "Hold", in "Controllers", it lets go when you release the buttons:
    keeping one of them pressed is enough.
 4. The buttons are changed in that same page: press them on the drawing of the controller. The game gets them too. If the
    gesture of a hand stays locked in VRChat, choose a combination without the stick.

Bed mode: it is off
 - Turn it on in "Home" and set the height of your bed: the floor of the game goes up to it. Only you turn it on and off.

Simple mode (Roblox and Minecraft): it is off
 1. It is turned on in the menu, in "Home", where you choose Roblox, Minecraft or both.
 2. In those games there are only the headset and the hands: the trackers are disconnected and the buttons are only for the game.
 3. When you leave the game, the trackers come back by themselves.

Space drag (moving the world with your hand): it is off
 1. It is turned on in the menu, in "Controllers", "Move the world".
 2. Push the right stick in, hold it and pull. The left stick puts everything back.
 3. The buttons are changed in the same place.

What to look at
 - Do you hear the two clicks in the T-pose, and does VRChat calibrate by itself?
 - In the menu, under the body: is your headset there? A Quest 3S may appear as "Quest 3 / 3S"; say which one it is in "More".
 - Sitting on the floor: does the back look natural and the hip touch the floor, without the belly going forward?
 - Standing: do the feet touch the floor, and is the waist at the right height?
 - When you turn, crouch, sit on a chair, sit on the floor and lie down: does the body do the same as you?
 - Are the elbows in their place? If not, it may be the grip pose of your controllers.
 - Is it smooth, or does it shake or arrive late? "Body" has two smoothing bars: one for the body and one for the legs.
 - In "Controllers", with SteamVR open: does it say that the buttons arrive, and does the one that you press light up?
 - Trigger and stick: does the controller vibrate, and does the leg of that side follow your hand? Does it let go the second time?
 - While you move the leg: does your avatar's hand stay still, and does it go back to its place when you let go?
 - With the simple mode on, in Roblox or Minecraft: do the trackers go away, and do they come back when you leave?
 - With the bed mode on: does the floor go up to the bed, is the avatar lying on the floor, and does everything go back when you turn it off?
 - With space drag on: does the world follow your hand, does the body move with you, and does the left stick put it back?
 - The menu inside SteamVR: does it look right, without flickering, and do the buttons answer?

If something fails
 With SteamVR open and right after it fails, open the menu on the desktop, go to "More" and press "Save diagnostics". It leaves a file on
 your desktop: send it, and say how your headset is connected (cable, Virtual Desktop, ALVR, Steam Link...). It has the settings and what
 was detected: headset, controllers, buttons, height of the floor and postures. Your user name is not there, and it is not sent by itself.

Uninstall
 In the list of installed apps of Windows. Without the installer: close SteamVR and delete the folder that you copied.
 The settings stay in  %APPDATA%\shauna.fbt.simulation , if you want to delete them too.


Licencia / License: GPL-3.0-or-later, sin ninguna garantía / without any warranty. LICENSE.txt, licenses/
