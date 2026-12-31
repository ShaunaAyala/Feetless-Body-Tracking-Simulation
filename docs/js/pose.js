export const POSTURES = ['chair', 'floor', 'lying_back', 'lying_front', 'lying_side', 'all_fours'];
export const MAX_FRAMES = 24;
export const MAX_MESSAGE = 2000;
export const PREFIX = 'FBT1-';
export const LOW_SEAT = 0.066;

const MOTIONS = ['none', 'swing', 'kick'];
const DIGITS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';
const MAX_TITLE = 96;
const MAX_AUTHOR = 64;
const UNIT = 8000;
const ANGLE = 10000;
const TURN = 32767;

export class PoseError extends Error {
	constructor(reason) {
		super(reason);
		this.reason = reason;
	}
}

const wrong = reason => {
	throw new PoseError(reason);
};
const clamp = (x, low, high) => Math.min(high, Math.max(low, x));
const list = (value, size) => (Array.isArray(value) && value.length === size && value.every(Number.isFinite) ? [...value] : wrong('not_pose'));

const shorten = (text, size) => {
	let bytes = 0;
	let result = '';
	for (const letter of text) {
		bytes += new TextEncoder().encode(letter).length;
		if (bytes > size) break;
		result += letter;
	}
	return result;
};
const clean = (text, size) => shorten(String(text ?? '').replace(/[\u0000-\u001f\u007f]/g, '').trim(), size).trim();

export const finish = pose => {
	const frames = pose.frames;
	if (!POSTURES.includes(pose.posture) || !Array.isArray(frames) || !frames.length) wrong('not_pose');
	if (frames.length > MAX_FRAMES) wrong('too_long');
	const seated = pose.posture === 'floor' && frames.some(frame => frame.height > 0);
	const heightOf = x => {
		if (pose.posture === 'all_fours') return clamp(x, 0.13, 0.34);
		if (!seated) return 0;
		return x > 0 ? clamp(x, 0.05, 0.25) : LOW_SEAT;
	};
	return {
		title: clean(pose.title, MAX_TITLE) || 'FBT',
		author: clean(pose.author, MAX_AUTHOR),
		posture: pose.posture,
		motion: frames.length === 1 && MOTIONS.includes(pose.motion) ? pose.motion : 'none',
		frames: frames.map(frame => {
			if (!Number.isFinite(frame.hip) || !Number.isFinite(frame.height)) wrong('not_possible');
			return {
				duration: frames.length === 1 ? 0 : clamp(Number.isFinite(frame.duration) ? frame.duration : 0.8, 0.1, 20),
				hip: clamp(frame.hip, -1, 1),
				height: heightOf(frame.height),
				feet: frame.feet.map(foot => {
					const length = Math.hypot(...foot.rotation);
					if (![...foot.position, ...foot.knee].every(x => Number.isFinite(x) && Math.abs(x) <= 3) || !(length >= 0.5)) wrong('not_possible');
					return { position: [...foot.position], rotation: foot.rotation.map(x => x / length), knee: [...foot.knee] };
				}),
			};
		}),
	};
};

const readFrame = json => ({
	duration: json.duracion,
	hip: json.cadera ?? 0,
	height: json.altura_cadera ?? 0,
	feet:
		Array.isArray(json.pies) && json.pies.length === 2
			? json.pies.map(foot => ({ position: list(foot?.posicion, 3), rotation: list(foot?.rotacion, 4), knee: list(foot?.rodilla, 3) }))
			: wrong('not_pose'),
});

export const fromFile = json => {
	if (typeof json !== 'object' || !json || typeof json.titulo !== 'string') wrong('not_pose');
	const frames = Array.isArray(json.fotogramas) && json.fotogramas.length ? json.fotogramas : [json];
	return finish({ title: json.titulo, author: json.autor, posture: json.postura, motion: json.movimiento, frames: frames.map(readFrame) });
};

const round = (x, digits = 5) => +x.toFixed(digits);
const writeFrame = frame => ({
	cadera: round(frame.hip),
	altura_cadera: round(frame.height),
	pies: frame.feet.map(foot => ({ posicion: foot.position.map(x => round(x)), rotacion: foot.rotation.map(x => round(x)), rodilla: foot.knee.map(x => round(x)) })),
});

export const toFile = (pose, from = 'SP - Classic') => ({
	version: 1,
	titulo: pose.title,
	autor: pose.author,
	postura: pose.posture,
	movimiento: pose.motion,
	...writeFrame(pose.frames[0]),
	desde: from,
	...(pose.frames.length > 1 ? { fotogramas: pose.frames.map(frame => ({ duracion: round(frame.duration, 2), ...writeFrame(frame) })) } : {}),
});

const checksum = data => {
	let crc = 0xffff;
	for (const byte of data) {
		crc ^= byte << 8;
		for (let bit = 0; bit < 8; ++bit) crc = (crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1) & 0xffff;
	}
	return crc;
};

export const toCode = pose => {
	const data = [];
	const number = x => data.push(x & 255, (x >> 8) & 255);
	const real = (x, scale) => number(Math.round(clamp(x * scale, -32767, 32767)));
	const vector = (v, scale) => v.forEach(x => real(x, scale));
	const string = (text, size) => {
		const bytes = new TextEncoder().encode(shorten(text, size));
		data.push(bytes.length, ...bytes);
	};
	data.push(1, POSTURES.indexOf(pose.posture) + (MOTIONS.indexOf(pose.motion) << 4), pose.frames.length);
	string(pose.title, MAX_TITLE);
	string(pose.author, MAX_AUTHOR);
	for (const frame of pose.frames) {
		number(Math.round(frame.duration * 100));
		real(frame.hip, ANGLE);
		real(frame.height, ANGLE);
		for (const foot of frame.feet) {
			vector(foot.position, UNIT);
			const sign = foot.rotation[3] < 0 ? -1 : 1;
			vector(foot.rotation.slice(0, 3).map(x => x * sign), TURN);
			vector(foot.knee, UNIT);
		}
	}
	number(checksum(data));

	let code = PREFIX;
	let bits = 0;
	let count = 0;
	for (const byte of data) {
		bits = ((bits << 8) | byte) & 0xffff;
		for (count += 8; count >= 6; count -= 6) code += DIGITS[(bits >> (count - 6)) & 63];
	}
	if (count) code += DIGITS[(bits << (6 - count)) & 63];
	return code;
};

export const fromCode = text => {
	const start = text.indexOf(PREFIX);
	if (start < 0) wrong('not_pose');
	const data = [];
	let bits = 0;
	let count = 0;
	for (const letter of text.slice(start + PREFIX.length)) {
		const digit = DIGITS.indexOf(letter);
		if (digit < 0) break;
		bits = ((bits << 6) | digit) & 0xffff;
		count += 6;
		if (count >= 8) {
			count -= 8;
			data.push((bits >> count) & 255);
		}
	}
	const end = data.length - 2;
	if (end < 2 || checksum(data.slice(0, end)) !== (data[end] | (data[end + 1] << 8))) wrong('broken_code');

	let position = 0;
	const byte = () => (position < end ? data[position++] : wrong('broken_code'));
	const number = () => byte() | (byte() << 8);
	const real = scale => ((number() << 16) >> 16) / scale;
	const vector = scale => [real(scale), real(scale), real(scale)];
	const string = () => new TextDecoder().decode(new Uint8Array(Array.from({ length: byte() }, byte)));
	if (byte() !== 1) wrong('new_version');
	const kind = byte();
	if ((kind & 15) >= POSTURES.length || kind >> 4 >= MOTIONS.length) wrong('new_version');
	const frames = byte();
	const pose = { posture: POSTURES[kind & 15], motion: MOTIONS[kind >> 4], title: string(), author: string(), frames: [] };
	for (let i = 0; i < frames; ++i)
		pose.frames.push({
			duration: number() / 100,
			hip: real(ANGLE),
			height: real(ANGLE),
			feet: [0, 1].map(() => {
				const place = vector(UNIT);
				const turn = vector(TURN);
				return { position: place, rotation: [...turn, Math.sqrt(Math.max(0, 1 - turn.reduce((sum, x) => sum + x * x, 0)))], knee: vector(UNIT) };
			}),
		});
	if (position !== end) wrong('broken_code');
	return finish(pose);
};

export const readAll = text => {
	if (!text.includes(PREFIX)) {
		let json;
		try {
			json = JSON.parse(text.replace(/^\ufeff/, ''));
		} catch {
			wrong('not_pose');
		}
		return [fromFile(json)];
	}
	const found = new Map();
	for (let i = text.indexOf(PREFIX); i >= 0; i = text.indexOf(PREFIX, i + PREFIX.length)) {
		const pose = fromCode(text.slice(i));
		found.set(toCode(pose), pose);
	}
	return [...found.values()];
};

export const duration = pose => pose.frames.reduce((sum, frame) => sum + frame.duration, 0);

export const at = (pose, seconds) => {
	const frames = pose.frames;
	const total = duration(pose);
	if (frames.length === 1 || !(total > 0)) return frames[0];
	let t = Math.max(0, seconds) % total;
	let i = 0;
	while (i + 1 < frames.length && t >= frames[i].duration) t -= frames[i++].duration;
	const get = n => frames[(n + frames.length) % frames.length];
	const [before, from, to, after] = [get(i - 1), get(i), get(i + 1), get(i + 2)];
	const length = from.duration;
	const x = clamp(t / length, 0, 1);
	const x2 = x * x;
	const x3 = x2 * x;
	const curve = value => {
		const [a, b, c, d] = [before, from, to, after].map(value);
		return b.map((_, k) => {
			const leaving = (c[k] - a[k]) * (length / (before.duration + length));
			const arriving = (d[k] - b[k]) * (length / (length + to.duration));
			return b[k] * (2 * x3 - 3 * x2 + 1) + leaving * (x3 - 2 * x2 + x) + c[k] * (3 * x2 - 2 * x3) + arriving * (x3 - x2);
		});
	};
	const [hip, height] = curve(frame => [frame.hip, frame.height]);
	return {
		duration: length,
		hip,
		height,
		feet: [0, 1].map(side => {
			const reference = from.feet[side].rotation;
			const turn = curve(frame => {
				const q = frame.feet[side].rotation;
				return q.reduce((sum, v, k) => sum + v * reference[k], 0) < 0 ? q.map(v => -v) : q;
			});
			const size = Math.hypot(...turn);
			return {
				position: curve(frame => frame.feet[side].position),
				knee: curve(frame => frame.feet[side].knee),
				rotation: size > 1e-3 ? turn.map(v => v / size) : reference,
			};
		}),
	};
};

const LABELS = { chair: 'Chair', floor: 'Floor', lying_back: 'On the back', lying_front: 'On the front', lying_side: 'On the side', all_fours: 'All fours' };
const plain = text => text.replace(/([\\*_~|`<>[\]()#:])/g, '\\$1').replace(/@/g, '@\u200b');
const emojiFor = (name, ids) => (ids?.[name] ? `<:${name}:${ids[name]}>` : `:${name}:`);

export const toMessage = (pose, { site = '', emoji = {} } = {}) => {
	const code = toCode(pose);
	const animated = pose.frames.length > 1;
	const icons = [emojiFor(`fbt_${pose.posture}`, emoji), ...(animated ? [emojiFor('fbt_animated', emoji)] : [])].join(' ');
	const about = [LABELS[pose.posture], animated ? `${pose.frames.length} frames, ${duration(pose).toFixed(1)} s` : 'Still pose'].join(' · ');
	const build = link => `${icons} **${plain(pose.title)}**${pose.author ? ` by ${plain(pose.author)}` : ''}\n${about}${link}\n\`\`\`\n${code}\n\`\`\``;
	const linked = site ? build(` · [Open it](<${site}#${code}>)`) : '';
	return linked && linked.length <= MAX_MESSAGE ? linked : build('');
};
