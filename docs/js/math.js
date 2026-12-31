export const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
export const add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k];
export const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
export const length = a => Math.hypot(...a);
export const unit = a => {
	const l = length(a) || 1;
	return [a[0] / l, a[1] / l, a[2] / l];
};
export const mix = (a, b, t) => a + (b - a) * t;
export const mixVector = (a, b, t) => a.map((x, i) => mix(x, b[i], t));
export const clamp = (x, low, high) => Math.min(high, Math.max(low, x));
export const without = (v, axis) => add(v, axis, -dot(v, axis));

export const axes = ([x, y, z, w]) => [
	[1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)],
	[2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)],
	[2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)],
];
export const turn = (R, v) => [0, 1, 2].map(i => R[0][i] * v[0] + R[1][i] * v[1] + R[2][i] * v[2]);
export const mixTurn = (a, b, t) => {
	const s = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -1 : 1;
	const q = a.map((x, i) => mix(x, b[i] * s, t));
	const l = Math.hypot(...q);
	return q.map(x => x / l);
};
export const multiply = (A, B) => B.map(v => turn(A, v));
export const transpose = R => [0, 1, 2].map(i => [R[0][i], R[1][i], R[2][i]]);
export const aroundX = t => [[1, 0, 0], [0, Math.cos(t), Math.sin(t)], [0, -Math.sin(t), Math.cos(t)]];
export const aroundY = t => [[Math.cos(t), 0, -Math.sin(t)], [0, 1, 0], [Math.sin(t), 0, Math.cos(t)]];
export const aroundZ = t => [[Math.cos(t), Math.sin(t), 0], [-Math.sin(t), Math.cos(t), 0], [0, 0, 1]];
export const quaternion = R => {
	const m = (r, c) => R[c][r];
	const t = m(0, 0) + m(1, 1) + m(2, 2);
	let q;
	if (t > 0) {
		const s = Math.sqrt(t + 1) * 2;
		q = [(m(2, 1) - m(1, 2)) / s, (m(0, 2) - m(2, 0)) / s, (m(1, 0) - m(0, 1)) / s, s / 4];
	} else {
		const i = m(0, 0) > m(1, 1) && m(0, 0) > m(2, 2) ? 0 : m(1, 1) > m(2, 2) ? 1 : 2;
		const j = (i + 1) % 3;
		const k = (i + 2) % 3;
		const s = Math.sqrt(1 + m(i, i) - m(j, j) - m(k, k)) * 2;
		q = [0, 0, 0, (m(k, j) - m(j, k)) / s];
		q[i] = s / 4;
		q[j] = (m(j, i) + m(i, j)) / s;
		q[k] = (m(k, i) + m(i, k)) / s;
	}
	const l = Math.hypot(...q);
	return q.map(x => x / l);
};

export const bone = (from, to, front) => {
	const y = unit(sub(from, to));
	const z = unit(add(front.map(x => -x), y, dot(front, y)));
	return [cross(y, z), y, z];
};
export const carry = (a, b, v) => {
	const c = cross(a, b);
	const k = 1 / Math.max(1 + dot(a, b), 0.05);
	const e = cross(c, v);
	return add(add(v, e), cross(c, e), k);
};
export const project = (a, b) => {
	const r = new Float32Array(16);
	for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) for (let k = 0; k < 4; k++) r[i * 4 + j] += b[i * 4 + k] * a[k * 4 + j];
	return r;
};
