import './links.js';
import './donate.js';
import './download.js';
import './scroll.js';
import { blend, buildScene, createCamera, createPainter, fit, loadEverything, sample, SEAT, still, viewOf, VIEWS } from './doll.js';
import { fromFile, POSTURES, toCode } from './pose.js';
import { onLanguage, setUpLanguage, text } from './text.js';

const $ = selector => document.querySelector(selector);
const DEMOS = { stand: [0.4, 0.08], chair: [0.72, 0.12], floor: [0.62, 0.16], lie: [1.05, 0.24], tpose: [0.22, 0.06] };
const icon = posture => {
	const image = new Image();
	image.src = `emoji/fbt_${posture}.svg`;
	image.alt = '';
	return image;
};
const press = (group, button) => group.querySelectorAll('button').forEach(b => b.setAttribute('aria-pressed', b === button));

const start = async () => {
	setUpLanguage();
	const data = await loadEverything();
	const legs = [fromFile(data.poses['floor/SP - Classic']), fromFile(data.poses['floor/SP - Cute']), fromFile(data.poses['floor/SP - Relax'])];
	$('#sample').textContent = toCode({ title: 'Restless legs', author: '', posture: 'floor', motion: 'none', frames: legs.map(pose => ({ ...pose.frames[0], duration: 0.8 })) });

	const canvas = $('#stage');
	const painter = createPainter(canvas, data);
	const spare = document.createElement('canvas');
	const small = createPainter(spare, data);

	let posture = 'chair';
	const gallery = () => {
		const list = $('#poses');
		const cards = [];
		for (const clip of Object.values(data.clips)) {
			if (clip.group !== posture) continue;
			const link = document.createElement('a');
			link.href = `create.html#from=${encodeURIComponent(`${posture}/${clip.name}`)}`;
			const picture = document.createElement('canvas');
			const name = document.createElement('span');
			name.textContent = clip.name.replace('SP - ', '');
			link.append(picture, name);
			cards.push(link);
			if (!small) continue;
			const [width, height] = [560, 500];
			if (spare.width !== width) [spare.width, spare.height] = [width, height];
			const joints = data.frame(clip, 0);
			const seated = posture === 'chair';
			small.paint(buildScene(joints, data.height, { seat: seated ? SEAT : 0, size: 1.3 }), viewOf([joints], ...VIEWS[posture], seated ? 0.66 : posture === 'floor' ? 0.76 : 0.88), width, height);
			[picture.width, picture.height] = [width, height];
			picture.getContext('2d').drawImage(spare, 0, 0);
		}
		list.replaceChildren(...cards);
	};
	const postures = $('#postures');
	const demos = $('#demo');
	const labels = () => {
		postures.replaceChildren(
			...POSTURES.map(name => {
				const button = document.createElement('button');
				button.append(icon(name), text(`posture.${name}`));
				button.setAttribute('aria-pressed', name === posture);
				button.onclick = () => {
					posture = name;
					press(postures, button);
					gallery();
				};
				return button;
			}),
		);
		demos.replaceChildren(
			...Object.keys(DEMOS).map(name => {
				const button = document.createElement('button');
				button.textContent = text(`demo.${name}`);
				button.setAttribute('aria-pressed', name === demo);
				button.onclick = () => {
					choose(name);
					automatic = false;
				};
				return button;
			}),
		);
	};

	let demo = 'stand';
	let clip = data.clips['demo/stand'];
	let began = performance.now();
	let from = null;
	let shown = null;
	let automatic = true;
	const camera = createCamera(canvas);
	const narrow = matchMedia('(max-width: 860px)');
	const aim = () => camera.go({ ...viewOf(sample(data, clip), ...DEMOS[demo], narrow.matches ? 1 : 1.12), shiftX: narrow.matches ? 0 : 0.42, shiftY: narrow.matches ? 0 : 0.02 });
	const choose = name => {
		demo = name;
		clip = data.clips[`demo/${name}`];
		began = performance.now();
		if (shown) from = { joints: shown, time: began };
		aim();
		[...demos.children].forEach((b, i) => b.setAttribute('aria-pressed', Object.keys(DEMOS)[i] === name));
	};
	labels();
	onLanguage(labels);
	gallery();
	narrow.addEventListener('change', aim);
	aim();
	camera.now = { ...camera.goal };
	if (!painter) {
		$('#notice').textContent = text('no3d');
		$('#notice').hidden = false;
		return;
	}

	let visible = true;
	new IntersectionObserver(([entry]) => (visible = entry.isIntersecting)).observe(canvas);
	let last = 0;
	const draw = time => {
		requestAnimationFrame(draw);
		if (!visible) return;
		const dt = Math.min(0.1, (time - last) / 1000);
		last = time;
		const [width, height] = fit(canvas);
		if (!width || !height) return;
		const length = clip.count / data.fps;
		let seconds = Math.max(0, (time - began) / 1000);
		if (still()) seconds = length * 0.45;
		else if (seconds > length) {
			const names = Object.keys(DEMOS);
			if (automatic) choose(names[(names.indexOf(demo) + 1) % names.length]);
			else {
				began = time;
				from = { joints: shown, time };
			}
			seconds = 0;
		}
		let joints = data.at(clip, seconds);
		if (from) {
			const x = Math.min(1, Math.max(0, (time - from.time) / 550));
			joints = blend(from.joints, joints, x * x * (3 - 2 * x));
			if (x >= 1) from = null;
		}
		shown = joints;
		painter.paint(buildScene(joints, data.height, { seat: demo === 'chair' ? SEAT : 0 }), camera.step(dt), width, height);
	};
	requestAnimationFrame(draw);
};

start().catch(error => {
	console.error(error);
	$('#notice').textContent = text('failed');
	$('#notice').hidden = false;
});
