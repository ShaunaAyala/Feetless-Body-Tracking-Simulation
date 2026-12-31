import { config } from './config.js';
import { blend, buildScene, createCamera, createPainter, fit, loadEverything, metresPerPixel, SEAT, still, toScreen, viewOf, VIEWS } from './doll.js';
import { ANGLES, BASES, createLegs } from './legs.js';
import { add, clamp, sub } from './math.js';
import { at, duration, finish, fromFile, MAX_FRAMES, PoseError, POSTURES, PREFIX, readAll, toCode, toFile, toMessage } from './pose.js';
import { decimal, onLanguage, setUpLanguage, text, translate } from './text.js';

const $ = selector => document.querySelector(selector);
const DRAFT = 'shauna.fbt.simulation.draft';
const PLAY = 'M7 4.5v15l13-7.5z';
const PAUSE = 'M6 4.5h4.5v15H6zM13.5 4.5H18v15h-4.5z';
const button = (label, click) => {
	const b = document.createElement('button');
	b.type = 'button';
	b.append(...[label].flat());
	b.onclick = () => click(b);
	return b;
};
const toast = message => {
	const e = $('#toast');
	e.textContent = message;
	e.classList.add('on');
	clearTimeout(toast.timer);
	toast.timer = setTimeout(() => e.classList.remove('on'), 2600);
};

const start = async () => {
	setUpLanguage();
	const data = await loadEverything();
	const legs = createLegs(data, data.height);
	const canvas = $('#stage');
	const painter = createPainter(canvas, data);
	const spare = document.createElement('canvas');
	const small = createPainter(spare, data);
	const camera = createCamera(canvas);

	const state = { posture: 'chair', from: 'SP - Classic', motion: 'none', frames: [], now: 0, side: 1, both: false, title: '', author: '' };
	let playing = false;
	let began = 0;
	let dragging = false;
	let movie = null;
	let shown = null;
	let from = null;

	const included = (posture, name) => fromFile(data.poses[`${posture}/${name}`]);
	const current = () => state.frames[state.now];
	const animated = () => state.frames.length > 1;
	const frames = () => state.frames.map(legs.close);
	const result = () => finish({ title: state.title.trim(), author: state.author.trim(), posture: state.posture, motion: state.motion, frames: frames() });
	const load = pose => {
		state.posture = pose.posture;
		state.motion = pose.motion;
		state.frames = pose.frames.map(frame => legs.open(pose.posture, state.from, frame));
		state.now = 0;
	};

	const history = { back: [], forward: [], key: null, time: 0 };
	const photo = () => JSON.stringify({ ...state, frames: state.frames.map(({ hip, tilt, duration: seconds, feet }) => ({ hip, tilt, duration: seconds, feet })) });
	const restore = saved => {
		const old = JSON.parse(saved);
		const { name, joints, frame } = legs.body(old.posture, old.from);
		Object.assign(state, old, { from: name, frames: old.frames.map(f => ({ ...f, posture: old.posture, joints, frame })) });
	};
	const remember = key => {
		const time = performance.now();
		if (key && key === history.key && time - history.time < 900) {
			history.time = time;
			return;
		}
		Object.assign(history, { key, time, forward: [] });
		history.back.push(photo());
		if (history.back.length > 100) history.back.shift();
	};
	const travel = (to, back) => {
		if (!to.length) return;
		const posture = state.posture;
		back.push(photo());
		restore(to.pop());
		history.key = null;
		refresh(state.posture !== posture);
	};

	const pause = () => {
		playing = false;
		refreshTime();
	};
	const play = () => {
		if (!animated()) return;
		playing = true;
		began = performance.now();
		movie = { duration: 0, frames: frames() };
		refreshTime();
	};

	const draft = () => {
		clearTimeout(draft.timer);
		draft.timer = setTimeout(() => {
			try {
				localStorage.setItem(DRAFT, photo());
			} catch {}
		}, 400);
	};

	const picture = (target, joints, posture) => {
		if (!small) return;
		const [width, height] = [252, 222];
		if (spare.width !== width) [spare.width, spare.height] = [width, height];
		const seated = posture === 'chair';
		small.paint(buildScene(joints, data.height, { seat: seated ? SEAT : 0, size: 1.3 }), viewOf([joints], ...VIEWS[posture], seated ? 0.74 : posture === 'floor' ? 0.84 : 1), width, height);
		[target.width, target.height] = [width, height];
		target.getContext('2d').drawImage(spare, 0, 0);
	};

	const slider = (id, low, high, read, write, unit = ' °', step = 1) => {
		const label = document.createElement('label');
		label.className = 'bar';
		label.innerHTML = `<b data-t="create.${id}"></b><output></output><small data-t="create.${id}.help"></small><input type="range" min="${low}" max="${high}" step="${step}">`;
		const input = label.querySelector('input');
		input.oninput = () => {
			pause();
			remember(id);
			write(+input.value);
			refresh();
		};
		label.refresh = () => {
			const value = read();
			input.value = value;
			input.style.setProperty('--v', `${clamp(((value - low) / (high - low)) * 100, 0, 100)}%`);
			label.querySelector('output').textContent = Math.round(value) + unit;
		};
		return label;
	};
	const angle = (id, i) =>
		slider(
			id,
			...ANGLES[i],
			() => current().feet[state.side].angles[i],
			value => {
				current().feet[state.side].angles[i] = value;
				if (state.both) legs.twin(current(), state.side);
			},
		);
	const sliders = [angle('toes', 0), angle('twist', 1), angle('edge', 2)];
	const tilt = slider('tilt', -40, 40, () => current().tilt, value => (current().tilt = value));
	const height = slider('height', 13, 34, () => (current().hip[1] / data.height) * 100, value => legs.lift(current(), value / 100), ' %');
	$('#foot').append(...sliders);
	const seat = slider('seat', 5, 25, () => (current().hip[1] / data.height) * 100, value => legs.lift(current(), value / 100), ' %');
	$('#hips').append(tilt, height, seat);

	const DOTS = [['hip', -1], ['knee', 0], ['knee', 1], ['foot', 0], ['foot', 1]];
	let lastCamera = null;
	const dots = DOTS.map(([kind, side]) => {
		const dot = document.createElementNS('http://www.w3.org/2000/svg', 'g');
		dot.setAttribute('class', 'dot');
		dot.setAttribute('tabindex', '0');
		dot.setAttribute('role', 'button');
		dot.dataset.label = `create.dot.${kind}${side < 0 ? '' : side}`;
		dot.innerHTML = `<circle r="24" fill="transparent"/><circle class="mark" r="${kind === 'foot' ? 13 : 10}"/>`;
		const place = () => {
			if (kind === 'hip') return current().hip;
			const leg = legs.leg(current(), side);
			return kind === 'foot' ? leg.p : leg.knee;
		};
		let first = null;
		const begin = () => {
			pause();
			remember();
			if (side >= 0) state.side = side;
			first = { p: [...place()], tilt: current().tilt };
			refresh();
		};
		const move = (shift, down) => {
			const pose = current();
			if (kind === 'hip') {
				if (state.posture === 'all_fours') legs.lift(pose, (first.p[1] - down) / data.height);
				else pose.tilt = clamp(first.tilt + down * 200, -40, 40);
			} else if (kind === 'foot') legs.moveFoot(pose, side, add(first.p, shift));
			else pose.feet[side].pole = sub(add(first.p, shift), legs.leg(pose, side).S);
			if (side >= 0 && state.both) legs.twin(pose, side);
			refresh();
		};
		dot.onpointerdown = e => {
			dot.setPointerCapture(e.pointerId);
			begin();
			[first.x, first.y] = [e.clientX, e.clientY];
			dragging = true;
			e.preventDefault();
		};
		dot.onpointermove = e => {
			if (!dragging || !first || !e.buttons) return;
			const scale = metresPerPixel(lastCamera, first.p, canvas.clientHeight);
			const [x, y] = [(e.clientX - first.x) * scale, (e.clientY - first.y) * scale];
			move(add(lastCamera.x.map(v => v * x), lastCamera.y, -y), y);
		};
		dot.onpointerup = dot.onpointercancel = () => {
			dragging = false;
			first = null;
			refresh();
		};
		dot.onkeydown = e => {
			const step = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, 1], ArrowDown: [0, -1] }[e.key];
			if (!step) return;
			e.preventDefault();
			begin();
			move(add(lastCamera.x.map(v => v * step[0] * 0.015), lastCamera.y, step[1] * 0.015), -step[1] * 0.015);
		};
		dot.refresh = () => {
			const [x, y] = toScreen(lastCamera, place(), canvas.clientWidth, canvas.clientHeight);
			dot.setAttribute('transform', `translate(${x.toFixed(1)} ${y.toFixed(1)})`);
		};
		dot.classList.toggle('on', false);
		$('#dots').append(dot);
		return dot;
	});

	const press = (group, value) => $(group).querySelectorAll('button').forEach(b => b.setAttribute('aria-pressed', b.dataset.value === String(value)));
	const refreshTime = () => {
		$('#play').disabled = !animated();
		$('#play path').setAttribute('d', playing ? PAUSE : PLAY);
		$('#play').setAttribute('aria-label', text(playing ? 'time.pause' : 'time.play'));
		$('#sum').textContent = animated() ? `${decimal(state.frames.reduce((sum, f) => sum + f.duration, 0))} s` : '';
		$('#dots').style.display = playing ? 'none' : '';
		if (!playing) $('#clock i').style.width = '0';
	};
	const refreshFrames = () => {
		const list = $('#frames');
		const cards = state.frames.map((pose, i) => {
			const card = button('', () => {
				pause();
				state.now = i;
				refresh();
			});
			card.setAttribute('aria-label', text('time.frame', i + 1));
			card.setAttribute('aria-pressed', i === state.now);
			const image = document.createElement('canvas');
			const number = document.createElement('i');
			number.textContent = i + 1;
			card.append(image, number);
			picture(image, legs.joints(pose), state.posture);
			return card;
		});
		const more = button('+', () => {
			if (state.frames.length >= MAX_FRAMES) {
				toast(text('time.full'));
				return;
			}
			pause();
			remember();
			const copy = structuredClone(current());
			current().duration ||= 0.8;
			copy.duration ||= 0.8;
			state.frames.splice(state.now + 1, 0, copy);
			state.now += 1;
			refresh();
			$('#frames .add').scrollIntoView({ block: 'nearest', inline: 'end' });
		});
		more.className = 'add';
		more.setAttribute('aria-label', text('time.add'));
		more.title = text('time.add');
		const scroll = list.scrollLeft;
		list.replaceChildren(...cards, more);
		list.scrollLeft = scroll;
	};
	let waiting = 0;
	const refresh = (whole = false) => {
		const several = animated();
		sliders.forEach(s => s.refresh());
		tilt.refresh();
		height.refresh();
		seat.refresh();
		tilt.hidden = state.posture === 'all_fours';
		height.hidden = !tilt.hidden;
		seat.hidden = state.posture !== 'floor';
		press('#side', state.side);
		press('#motions', state.motion);
		press('#postures', state.posture);
		$('#both').checked = state.both;
		$('#frame').hidden = !several;
		$('#idle').hidden = several;
		$('#ready').hidden = several;
		$('#kneeling').hidden = state.posture !== 'all_fours';
		$('#which').textContent = text('time.frame', state.now + 1);
		$('#earlier').disabled = state.now === 0;
		$('#later').disabled = state.now === state.frames.length - 1;
		const bar = $('#duration');
		const seconds = current().duration || 0.8;
		bar.querySelector('b').textContent = text(state.now === state.frames.length - 1 ? 'time.first' : 'time.next');
		bar.querySelector('output').textContent = `${decimal(seconds, 2)} s`;
		bar.querySelector('input').value = seconds;
		bar.querySelector('input').style.setProperty('--v', `${clamp(((seconds - 0.1) / 2.9) * 100, 0, 100)}%`);
		$('#undo').disabled = !history.back.length;
		$('#redo').disabled = !history.forward.length;
		$('#warning').classList.toggle('on', legs.crossing(current()));
		dots.forEach((dot, i) => {
			dot.classList.toggle('on', DOTS[i][1] === state.side);
			dot.setAttribute('aria-label', text(dot.dataset.label));
		});
		if (document.activeElement !== $('#name')) $('#name').value = state.title;
		if (document.activeElement !== $('#author')) $('#author').value = state.author;
		refreshTime();
		clearTimeout(waiting);
		if (dragging) waiting = setTimeout(refreshFrames, 160);
		else refreshFrames();
		if (whole) {
			const list = $('#from');
			list.replaceChildren(...Object.values(data.clips).filter(c => c.group === state.posture).map(c => new Option(c.name.replace('SP - ', ''), c.name)));
			list.value = state.from;
			aim();
		}
		draft();
	};
	const aim = (turn = VIEWS[state.posture][0], tiltTo = VIEWS[state.posture][1]) => camera.go({ ...viewOf(state.frames.map(pose => legs.joints(pose)), turn, tiltTo, 1.06) });

	const labels = () => {
		translate();
		$('#postures').replaceChildren(
			...POSTURES.map(posture => {
				const image = new Image();
				image.src = `emoji/fbt_${posture}.svg`;
				image.alt = '';
				const b = button([image, text(`posture.${posture}`)], () => {
					if (posture === state.posture) return;
					pause();
					remember();
					if (shown) from = { joints: shown, time: performance.now() };
					state.from = BASES[posture];
					load(included(posture, state.from));
					refresh(true);
				});
				b.dataset.value = posture;
				return b;
			}),
		);
		const group = (selector, options, click) =>
			$(selector).replaceChildren(
				...options.map(([value, key]) => {
					const b = button(text(key), () => click(value));
					b.dataset.value = value;
					return b;
				}),
			);
		group('#side', [[0, 'create.left'], [1, 'create.right']], side => {
			state.side = side;
			refresh();
		});
		group('#motions', [['none', 'create.none'], ['swing', 'create.swing'], ['kick', 'create.kick']], motion => {
			remember();
			state.motion = motion;
			refresh();
		});
		group('#presets', [['tap', 'create.tap'], ['legs', 'create.legs'], ['rock', 'create.rock']], preset => {
			remember();
			const base = current();
			const other = [structuredClone(base)];
			if (preset === 'tap') {
				base.duration = 0.35;
				other[0].duration = 0.35;
				const angles = other[0].feet[state.side].angles;
				angles[0] = angles[0] > ANGLES[0][1] - 24 ? angles[0] - 24 : angles[0] + 24;
			} else if (preset === 'legs') {
				other.push(structuredClone(base));
				[0, 1].forEach(side => {
					legs.bendKnee(other[0], side, side ? -14 : 14);
					legs.bendKnee(other[1], side, side ? 14 : -14);
				});
				[base, ...other].forEach(f => (f.duration = 0.7));
			} else {
				other[0].duration = base.duration = 0.9;
				if (state.posture === 'all_fours') legs.lift(other[0], other[0].hip[1] / data.height + (other[0].hip[1] / data.height > 0.27 ? -0.05 : 0.05));
				else other[0].tilt = clamp(base.tilt + 12, -40, 40);
			}
			state.motion = 'none';
			state.frames = [base, ...other];
			refresh();
			if (!still()) play();
		});
		group('#views', [[0, 'create.front'], [1, 'create.side'], [2, 'create.back'], [3, 'create.top']], view => {
			const [turn, tiltTo] = [[0, 0.1], [1.57, 0.08], [3.14, 0.12], [0.02, 1.25]][view];
			aim(turn, tiltTo);
		});
		if (state.frames.length) refresh();
	};

	$('#from').onchange = e => {
		pause();
		remember();
		if (shown) from = { joints: shown, time: performance.now() };
		const name = e.target.value;
		if (animated()) {
			const seconds = current().duration;
			const { joints, frame } = legs.body(state.posture, name);
			state.from = name;
			state.frames.forEach(pose => Object.assign(pose, { joints, frame }));
			state.frames[state.now] = legs.open(state.posture, name, { ...included(state.posture, name).frames[0], duration: seconds });
		} else {
			state.from = name;
			load(included(state.posture, name));
		}
		refresh();
	};
	$('#both').onchange = e => {
		pause();
		remember();
		state.both = e.target.checked;
		if (state.both) legs.twin(current(), state.side);
		refresh();
	};
	const edit = action => () => {
		pause();
		remember();
		action(current());
		refresh();
	};
	$('#rest').onclick = edit(pose => {
		legs.rest(pose, state.side);
		if (state.both) legs.twin(pose, state.side);
	});
	$('#copy').onclick = edit(pose => legs.twin(pose, state.side));
	const shift = step =>
		edit(() => {
			const [pose] = state.frames.splice(state.now, 1);
			state.now += step;
			state.frames.splice(state.now, 0, pose);
		});
	$('#earlier').onclick = shift(-1);
	$('#later').onclick = shift(1);
	$('#remove').onclick = edit(() => {
		state.frames.splice(state.now, 1);
		state.now = Math.min(state.now, state.frames.length - 1);
	});
	$('#duration input').oninput = e => {
		pause();
		remember('duration');
		current().duration = +e.target.value;
		refresh();
	};
	$('#play').onclick = () => (playing ? pause() : play());
	$('#undo').onclick = () => {
		pause();
		travel(history.back, history.forward);
	};
	$('#redo').onclick = () => {
		pause();
		travel(history.forward, history.back);
	};
	$('#name').oninput = e => {
		state.title = e.target.value;
		e.target.setCustomValidity('');
		draft();
	};
	$('#author').oninput = e => {
		state.author = e.target.value;
		draft();
	};
	addEventListener('keydown', e => {
		if (e.target.matches('input[type=text], textarea') || document.querySelector('dialog[open]')) return;
		const key = e.key.toLowerCase();
		if ((e.ctrlKey || e.metaKey) && key === 'z') {
			e.preventDefault();
			(e.shiftKey ? $('#redo') : $('#undo')).click();
		} else if ((e.ctrlKey || e.metaKey) && key === 'y') {
			e.preventDefault();
			$('#redo').click();
		} else if (key === ' ' && !e.target.closest('button, a, input, select, [role=button]')) {
			e.preventDefault();
			$('#play').click();
		}
	});

	const named = () => {
		const field = $('#name');
		const title = state.title.trim();
		const problem = !title ? 'name.missing' : /^sp\s*-/i.test(title) ? 'name.reserved' : '';
		if (!problem) return true;
		field.setCustomValidity(text(problem));
		field.scrollIntoView({ block: 'center' });
		field.reportValidity();
		toast(text(problem));
		return false;
	};
	$('#download').onclick = () => {
		if (!named()) return;
		const pose = result();
		const link = document.createElement('a');
		link.href = URL.createObjectURL(new Blob([`${JSON.stringify(toFile(pose, state.from), null, '\t')}\n`], { type: 'application/json' }));
		link.download = `${pose.title.replace(/[^\p{L}\p{N} _-]/gu, '').trim() || 'pose'}.json`;
		link.click();
		setTimeout(() => URL.revokeObjectURL(link.href), 2000);
		toast(text('saved'));
	};
	const copy = async (content, done) => {
		let ok = true;
		try {
			await navigator.clipboard.writeText(content);
		} catch {
			ok = false;
		}
		$('#copied').textContent = text(ok ? done : 'share.blocked');
		$('#raw').hidden = ok;
		$('#raw textarea').value = content;
		if (!ok) $('#raw textarea').select();
	};
	$('#share').onclick = () => {
		if (!named()) return;
		pause();
		const pose = result();
		const message = toMessage(pose, config);
		const several = pose.frames.length > 1;
		const icons = [pose.posture, ...(several ? ['animated'] : [])].map(name => {
			const image = new Image();
			image.src = `emoji/fbt_${name}.svg`;
			image.alt = `:fbt_${name}:`;
			return image;
		});
		const title = document.createElement('span');
		title.textContent = pose.title;
		$('#shown-name').replaceChildren(...icons, title);
		if (pose.author) {
			const author = document.createElement('span');
			author.textContent = `by ${pose.author}`;
			$('#shown-name').append(author);
		}
		$('#shown-kind').textContent = message.split('\n')[1].replace(/ · \[.*$/, '');
		$('#shown-code').textContent = toCode(pose);
		$('#sharing').showModal();
		copy(message, 'share.copied');
		$('#again').onclick = () => copy(message, 'share.copied');
		$('#only').onclick = () => copy(toCode(pose), 'share.code.copied');
		$('#send').hidden = !navigator.share;
		$('#send').onclick = () => navigator.share({ text: toMessage(pose, { site: config.site }) }).catch(() => {});
	};

	const accept = pose => {
		pause();
		remember();
		if (shown) from = { joints: shown, time: performance.now() };
		state.from = BASES[pose.posture];
		load(pose);
		state.title = pose.title;
		state.author = pose.author;
		$('#name').value = pose.title;
		$('#author').value = pose.author;
		refresh(true);
		$('#importing').close();
		toast(text('import.done', pose.title));
		if (animated() && !still()) play();
	};
	const receive = content => {
		$('#found').replaceChildren();
		try {
			const poses = readAll(content);
			if (poses.length === 1) accept(poses[0]);
			else {
				$('#problem').textContent = text('import.many', poses.length);
				$('#found').replaceChildren(...poses.map(pose => button(pose.title, () => accept(pose))));
			}
		} catch (error) {
			if (!(error instanceof PoseError)) throw error;
			$('#problem').textContent = text(`error.${error.reason}`);
		}
	};
	$('#import').onclick = () => {
		$('#pasted').value = '';
		$('#problem').textContent = '';
		$('#found').replaceChildren();
		$('#importing').showModal();
	};
	$('#open').onclick = () => receive($('#pasted').value);
	$('#pasted').onpaste = () => setTimeout(() => $('#pasted').value.includes(PREFIX) && receive($('#pasted').value));
	$('#file').onclick = () => $('#chosen').click();
	const readFile = async file => {
		if (!file) return;
		if (file.size > 1048576) {
			$('#problem').textContent = text('error.not_pose');
			return;
		}
		receive(await file.text());
	};
	$('#chosen').onchange = async e => {
		await readFile(e.target.files[0]);
		e.target.value = '';
	};
	document.addEventListener('dragover', e => e.preventDefault());
	document.addEventListener('drop', e => {
		e.preventDefault();
		if (!e.dataTransfer.files[0]) return;
		if (!$('#importing').open) $('#import').click();
		readFile(e.dataTransfer.files[0]);
	});

	load(included('chair', state.from));
	try {
		const saved = localStorage.getItem(DRAFT);
		if (saved) restore(saved);
	} catch {
		load(included('chair', 'SP - Classic'));
	}
	labels();
	onLanguage(labels);
	refresh(true);
	const address = () => {
		const hash = decodeURIComponent(location.hash.slice(1));
		if (!hash) return;
		window.history.replaceState(null, '', location.pathname + location.search);
		const wanted = hash.match(/^from=([a-z_]+)\/(.+)$/);
		if (wanted && data.poses[`${wanted[1]}/${wanted[2]}`]) {
			remember();
			state.from = wanted[2];
			load(included(wanted[1], wanted[2]));
			state.title = '';
			refresh(true);
		} else if (hash.includes(PREFIX)) {
			try {
				accept(readAll(hash)[0]);
			} catch (error) {
				toast(text(`error.${error.reason ?? 'not_pose'}`));
			}
		}
	};
	address();
	addEventListener('hashchange', address);
	camera.now = { ...camera.goal };

	if (!painter) {
		$('#failure').textContent = text('no3d');
		$('#failure').hidden = false;
		return;
	}
	let last = 0;
	const draw = time => {
		requestAnimationFrame(draw);
		const dt = Math.min(0.1, (time - last) / 1000);
		last = time;
		const [width, height_] = fit(canvas);
		if (!width || !height_) return;
		let joints;
		if (playing) {
			const total = duration(movie);
			const seconds = Math.max(0, (time - began) / 1000) % total;
			joints = legs.joints(legs.open(state.posture, state.from, at(movie, seconds)));
			$('#clock i').style.width = `${(seconds / total) * 100}%`;
		} else joints = legs.joints(current(), state.motion, dragging || still() ? 0 : time / 1000);
		if (from) {
			const x = clamp((time - from.time) / 450, 0, 1);
			joints = blend(from.joints, joints, x * x * (3 - 2 * x));
			if (x >= 1) from = null;
		}
		shown = joints;
		lastCamera = painter.paint(buildScene(joints, data.height, { seat: state.posture === 'chair' ? SEAT : 0 }), camera.step(dt), width, height_);
		if (!playing) dots.forEach(dot => dot.refresh());
	};
	requestAnimationFrame(draw);
};

start().catch(error => {
	console.error(error);
	$('#failure').textContent = text('failed');
	$('#failure').hidden = false;
});
