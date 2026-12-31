import { add, axes, bone, carry, clamp, cross, dot, length, mix, mixTurn, mixVector, project, sub, turn, unit } from './math.js';

const JOINTS = ['head', 'handL', 'handR', 'hips', 'kneeL', 'kneeR', 'footL', 'footR', 'chest', 'elbowL', 'elbowR'];
const STILL = matchMedia('(prefers-reduced-motion: reduce)');
export const still = () => STILL.matches;

const bytes = text => Uint8Array.from(atob(text), c => c.charCodeAt(0)).buffer;
const load = async name => {
	const answer = await fetch(new URL(`../data/${name}.json`, import.meta.url));
	if (!answer.ok) throw new Error(`${name}: ${answer.status}`);
	return answer.json();
};

export const loadEverything = async () => {
	const [doll, trackers, moves, poses] = await Promise.all(['doll', 'trackers', 'moves', 'poses'].map(load));
	const numbers = new Int16Array(bytes(moves.data));
	const clips = {};
	for (const clip of moves.clips) clips[`${clip.group}/${clip.name}`] = clip;
	const frame = (clip, index) => {
		if (clip.joints) return clip.joints;
		const start = (clip.start + index) * JOINTS.length * 7;
		const result = {};
		JOINTS.forEach((name, i) => {
			const n = numbers.subarray(start + i * 7, start + i * 7 + 7);
			result[name] = { p: [n[0] / 8191.75, n[1] / 8191.75, n[2] / 8191.75], q: [n[3] / 32767, n[4] / 32767, n[5] / 32767, n[6] / 32767] };
		});
		return result;
	};
	const at = (clip, seconds) => {
		if (clip.count < 2) return frame(clip, 0);
		const f = Math.min(seconds * moves.fps, clip.count - 1.001);
		const i = Math.floor(f);
		return blend(frame(clip, i), frame(clip, i + 1), f - i);
	};
	return { doll, trackers, poses, clips, frame, at, height: moves.height, fps: moves.fps };
};

export const blend = (a, b, t) => {
	const result = {};
	for (const name of JOINTS) result[name] = { p: mixVector(a[name].p, b[name].p, t), q: mixTurn(a[name].q, b[name].q, t) };
	return result;
};

const VERTEX = `layout(location=0) in vec3 p; layout(location=1) in vec3 n;
uniform mat4 VP, M; uniform mat3 G, V; uniform float e; uniform vec4 shade;
out vec3 o, w, v, q;
void main() {
	vec4 x = M * vec4(p * e, 1.);
	if (shade.w > 0.) { x.xz -= shade.xz * max(x.y, 0.); x.y = .002; }
	o = n; w = G * n; v = V * w; q = x.xyz;
	gl_Position = VP * x;
}`;
const FRAGMENT = `in vec3 o, w, v, q;
uniform vec3 c, eye, base, light; uniform vec4 shade; uniform int kind; uniform float alpha, flat_;
out vec4 s;
void main() {
	if (shade.w > 0.) { s = vec4(.30, .13, .55, 1.) * shade.w * smoothstep(1.75, 1.1, length(q.xz - vec2(0., .1))); return; }
	vec3 N = normalize(w), E = normalize(eye - q);
	if (kind == 0) {
		float d = dot(N, normalize(vec3(-.45, .72, -.53))) * .5 + .5, b = pow(1. - max(dot(N, E), 0.), 2.6);
		s = vec4(c * mix(vec3(.66, .58, .82), vec3(1.06, 1.04, 1.02), smoothstep(.12, .88, d)) + b * .30 * vec3(.95, .80, 1.), 1.);
		return;
	}
	vec3 m = normalize(flat_ > .5 ? o : v);
	float r = min(length(m.xy), 1.), d = dot(vec3(m.xy, sqrt(max(0., 1. - r * r))), normalize(vec3(-.45, .72, .53)));
	if (kind == 2) { s = vec4(mix(vec3(.97, .94, 1.) * (.88 + .14 * clamp(d, 0., 1.)), vec3(1.), clamp((d - .9) / .08, 0., 1.) * .8), 1.); return; }
	float rim = pow(r, 3.2), shine = pow(clamp((d - .93) / .05, 0., 1.), 1.5), glow = clamp(-m.y * .8 - .1, 0., 1.) * rim;
	vec3 k = base * (.86 + .22 * clamp(d, 0., 1.)) + (light - base) * rim * .75 + vec3(1., .55, .95) * glow * .28;
	k = mix(k, vec3(1.), shine);
	float a = clamp(.52 + .34 * rim + .5 * shine, 0., 1.) * alpha;
	s = vec4(clamp(k, 0., 1.) * a, a);
}`;
const rgb = hex => [1, 3, 5].map(i => parseInt(hex.slice(i, i + 2), 16) / 255);
const COLOURS = Object.fromEntries(Object.entries({ skin: '#fbf9ff', cloth: '#ffffff', tights: '#978dae', seat: '#f3effb', shoe: '#fbf9ff', device: '#4a4160', glass: '#1f1633' }).map(([k, v]) => [k, rgb(v)]));
const GLASS = { middle: [[0.6, 0.36, 0.98], [0.93, 0.8, 1]], left: [[0.47, 0.38, 0.98], [0.85, 0.84, 1]], right: [[0.72, 0.36, 0.95], [0.97, 0.82, 1]] };
const matrix = (p, R, s) => new Float32Array([...R[0].map(x => x * s[0]), 0, ...R[1].map(x => x * s[1]), 0, ...R[2].map(x => x * s[2]), 0, ...p, 1]);
const normals = (R, s) => new Float32Array([0, 1, 2].flatMap(i => R[i].map(x => x / s[i])));
const FIELD = 0.24;

export const cameraFor = (view, width, height) => {
	const f = 1 / Math.tan(FIELD);
	const distance = view.distance * Math.max(1, 0.92 / (width / height));
	const [s, k, sp, cp] = [Math.sin(view.turn), Math.cos(view.turn), Math.sin(view.tilt), Math.cos(view.tilt)];
	const z = [s * cp, sp, -k * cp];
	const x = unit(cross([0, 1, 0], z));
	const y = cross(z, x);
	const eye = add(view.centre, z, distance);
	const V = new Float32Array([x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0, -dot(x, eye), -dot(y, eye), -dot(z, eye), 1]);
	const [near, far] = [0.05, 30];
	const P = new Float32Array([(f * height) / width, 0, 0, 0, 0, f, 0, 0, 0, 0, (far + near) / (near - far), -1, 0, 0, (2 * far * near) / (near - far), 0]);
	P[8] = -(view.shiftX ?? 0);
	P[9] = -(view.shiftY ?? 0);
	return { x, y, z, eye, VP: project(P, V), V: new Float32Array([x[0], y[0], z[0], x[1], y[1], z[1], x[2], y[2], z[2]]) };
};
export const toScreen = (camera, p, width, height) => {
	const v = [0, 1, 3].map(i => camera.VP[i] * p[0] + camera.VP[4 + i] * p[1] + camera.VP[8 + i] * p[2] + camera.VP[12 + i]);
	return [((v[0] / v[2]) * 0.5 + 0.5) * width, (0.5 - (v[1] / v[2]) * 0.5) * height];
};
export const metresPerPixel = (camera, p, height) => (dot(sub(p, camera.eye), camera.z.map(x => -x)) * 2 * Math.tan(FIELD)) / height;

export const createPainter = (canvas, data) => {
	const gl = canvas.getContext('webgl2', { alpha: true, antialias: true, stencil: true });
	if (!gl) return null;
	const program = gl.createProgram();
	for (const [type, source] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, FRAGMENT]]) {
		const shader = gl.createShader(type);
		gl.shaderSource(shader, `#version 300 es\nprecision highp float;\n${source}`);
		gl.compileShader(shader);
		if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader));
		gl.attachShader(program, shader);
	}
	gl.linkProgram(program);
	const U = Object.fromEntries(['VP', 'M', 'G', 'V', 'e', 'shade', 'c', 'eye', 'base', 'light', 'kind', 'alpha', 'flat_'].map(name => [name, gl.getUniformLocation(program, name)]));
	const upload = mesh => {
		const array = gl.createVertexArray();
		gl.bindVertexArray(array);
		const buffer = (target, content) => {
			gl.bindBuffer(target, gl.createBuffer());
			gl.bufferData(target, content, gl.STATIC_DRAW);
		};
		buffer(gl.ARRAY_BUFFER, bytes(mesh.points));
		gl.enableVertexAttribArray(0);
		gl.vertexAttribPointer(0, 3, gl.SHORT, true, 0, 0);
		const packed = new Int8Array(bytes(mesh.normals));
		const aligned = new Int8Array(mesh.count * 4);
		for (let i = 0; i < mesh.count; i++) for (let k = 0; k < 3; k++) aligned[i * 4 + k] = packed[i * 3 + k];
		buffer(gl.ARRAY_BUFFER, aligned);
		gl.enableVertexAttribArray(1);
		gl.vertexAttribPointer(1, 3, gl.BYTE, true, 4, 0);
		const faces = new Uint16Array(bytes(mesh.faces));
		buffer(gl.ELEMENT_ARRAY_BUFFER, faces);
		return { array, scale: mesh.scale, colour: COLOURS[mesh.color], count: faces.length };
	};
	const parts = Object.fromEntries(Object.entries(data.doll).map(([k, v]) => [k, upload(v)]));
	const trackers = Object.fromEntries(Object.entries(data.trackers).map(([k, v]) => [k, { outside: upload(v.outside), inside: upload(v.inside) }]));

	const paint = (scene, view, width, height, { flat = false, shadow = true } = {}) => {
		const camera = cameraFor(view, width, height);
		gl.viewport(0, 0, width, height);
		gl.clearColor(0, 0, 0, 0);
		gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT | gl.STENCIL_BUFFER_BIT);
		gl.useProgram(program);
		gl.enable(gl.DEPTH_TEST);
		gl.enable(gl.CULL_FACE);
		gl.uniformMatrix4fv(U.VP, false, camera.VP);
		gl.uniformMatrix3fv(U.V, false, camera.V);
		gl.uniform3fv(U.eye, camera.eye);
		gl.uniform1f(U.flat_, flat ? 1 : 0);
		const one = (mesh, p, R, s) => {
			gl.bindVertexArray(mesh.array);
			gl.uniform1f(U.e, mesh.scale);
			gl.uniformMatrix4fv(U.M, false, matrix(p, R, s));
			gl.uniformMatrix3fv(U.G, false, normals(R, s));
			gl.frontFace(s[0] * s[1] * s[2] < 0 ? gl.CW : gl.CCW);
			gl.drawElements(gl.TRIANGLES, mesh.count, gl.UNSIGNED_SHORT, 0);
		};
		if (shadow) {
			gl.uniform4f(U.shade, -0.3, 0, -0.22, 0.2);
			gl.enable(gl.STENCIL_TEST);
			gl.stencilFunc(gl.EQUAL, 0, 255);
			gl.stencilOp(gl.KEEP, gl.KEEP, gl.INCR);
			gl.enable(gl.BLEND);
			gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
			gl.depthMask(false);
			gl.disable(gl.CULL_FACE);
			for (const o of scene.solid) one(parts[o.part], o.p, o.R, o.s);
			gl.disable(gl.STENCIL_TEST);
			gl.enable(gl.CULL_FACE);
		}
		gl.uniform4f(U.shade, 0, 0, 0, 0);
		gl.disable(gl.BLEND);
		gl.depthMask(true);
		gl.uniform1i(U.kind, 0);
		for (const o of scene.solid) {
			gl.uniform3fv(U.c, parts[o.part].colour);
			one(parts[o.part], o.p, o.R, o.s);
		}
		gl.enable(gl.BLEND);
		gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
		for (const o of [...scene.glass].sort((a, b) => length(sub(b.p, camera.eye)) - length(sub(a.p, camera.eye)))) {
			const s = [o.s, o.s, o.s];
			const mesh = trackers[o.part];
			gl.uniform3fv(U.base, GLASS[o.side][0]);
			gl.uniform3fv(U.light, GLASS[o.side][1]);
			gl.depthMask(true);
			gl.uniform1i(U.kind, 2);
			one(mesh.inside, o.p, o.R, s);
			gl.depthMask(false);
			gl.uniform1i(U.kind, 1);
			if (!flat) {
				gl.uniform1f(U.alpha, 0.55);
				gl.cullFace(gl.FRONT);
				one(mesh.outside, o.p, o.R, s);
				gl.cullFace(gl.BACK);
			}
			gl.uniform1f(U.alpha, 1);
			one(mesh.outside, o.p, o.R, s);
		}
		gl.depthMask(true);
		return camera;
	};
	return { paint };
};

export const buildScene = (j, h, { seat = 0, size = 1.15 } = {}) => {
	const solid = [];
	const glass = [];
	const put = (part, p, R, s = [h, h, h]) => solid.push({ part, p, R, s });
	const [head, chest, hips] = [axes(j.head.q), axes(j.chest.q), axes(j.hips.q)];
	const face = add(j.head.p, turn(head, [0, -0.076 * h, 0.052 * h]));
	for (const part of ['head', 'strap', 'headset', 'glass']) put(part, face, head);
	const nape = add(j.chest.p, turn(chest, [0, 0.088 * h, 0.004 * h]));
	const throat = add(face, turn(head, [0, 0.018 * h, 0.004 * h]));
	put('neck', mixVector(nape, throat, 0.5), bone(throat, nape, turn(chest, [0, 0, -1])), [h, Math.max(0.6 * h, length(sub(throat, nape)) / 0.085), h]);
	put('chest', j.chest.p, chest);
	put('hips', j.hips.p, hips);
	put('belly', mixVector(j.hips.p, j.chest.p, 0.46), bone(j.chest.p, j.hips.p, turn(axes(mixTurn(j.hips.q, j.chest.q, 0.5)), [0, 0, -1])), [h, Math.max(0.9 * h, length(sub(j.chest.p, j.hips.p)) / 0.185), h]);
	for (const [l, x, side] of [['L', -1, 'left'], ['R', 1, 'right']]) {
		const root = add(j.hips.p, turn(hips, [x * 0.047 * h, -0.012 * h, 0.002 * h]));
		const [knee, foot] = [j[`knee${l}`].p, j[`foot${l}`].p];
		const kneeAxes = axes(j[`knee${l}`].q);
		const footAxes = axes(j[`foot${l}`].q);
		const front = turn(kneeAxes, [0, 0, -1]);
		put('thigh', root, bone(root, knee, front), [h, length(sub(knee, root)) / 0.24, h]);
		put('shin', knee, bone(knee, foot, carry(unit(sub(knee, root)), unit(sub(foot, knee)), front)), [h, length(sub(foot, knee)) / 0.235, h]);
		put('foot', add(foot, turn(footAxes, [0, -0.006 * h, 0.006 * h])), footAxes, [h * 0.86, h * 0.86, h * 0.8]);
		const shoulder = add(j.chest.p, turn(chest, [x * 0.094 * h, 0.066 * h, 0.002 * h]));
		const [elbow, hand] = [j[`elbow${l}`].p, j[`hand${l}`].p];
		const inside = turn(axes(j[`elbow${l}`].q), [0, 0, -1]);
		const reach = length(sub(hand, elbow));
		const wrist = add(elbow, sub(hand, elbow), (reach - 0.028 * h) / reach);
		const armAxes = bone(shoulder, elbow, inside);
		put('arm', shoulder, armAxes, [h, length(sub(elbow, shoulder)) / 0.166, h]);
		put('sleeve', shoulder, armAxes);
		const wristAxes = bone(elbow, hand, carry(unit(sub(elbow, shoulder)), unit(sub(hand, elbow)), inside));
		put('forearm', elbow, wristAxes, [h, (reach - 0.028 * h) / 0.165, h]);
		put('hand', wrist, wristAxes, [-h * x, h, h]);
		put('controller', add(wrist, turn(wristAxes, [0, -0.03 * h, -0.012 * h])), wristAxes);
		glass.push({ part: 'knee', side, p: add(knee, turn(kneeAxes, [0, 0, -0.078])), R: kneeAxes, s: 1.05 * size });
		glass.push({ part: 'foot', side, p: foot, R: footAxes, s: 1.08 });
		glass.push({ part: 'elbow', side, p: add(elbow, turn(armAxes, [x * 0.012, 0, 0.047])), R: armAxes, s: size });
	}
	glass.push({ part: 'chest', side: 'middle', p: add(j.chest.p, turn(chest, [0, 0.005, -0.105])), R: chest, s: 1.1 * size });
	glass.push({ part: 'hips', side: 'middle', p: add(j.hips.p, turn(hips, [0, 0.018, -0.099])), R: hips, s: 1.05 * size });
	if (seat) solid.push({ part: 'seat', p: [0, seat, 0.45], R: [[1, 0, 0], [0, 1, 0], [0, 0, 1]], s: [h * 1.05, seat / 0.22, h * 1.05] });
	return { solid, glass };
};

export const SEAT = 0.375;
export const VIEWS = { chair: [0.62, 0.12], floor: [0.5, 0.24], lying_back: [0.95, 0.42], lying_front: [0.8, 0.34], lying_side: [0.42, 0.4], all_fours: [1.02, 0.16] };

export const viewOf = (frames, turnTo, tilt, room = 1) => {
	const low = [9, 9, 9];
	const high = [-9, -9, -9];
	for (const j of frames)
		for (const name of JOINTS)
			for (let k = 0; k < 3; k++) {
				low[k] = Math.min(low[k], j[name].p[k]);
				high[k] = Math.max(high[k], j[name].p[k]);
			}
	high[1] += 0.14;
	low[1] = Math.min(low[1], 0);
	const middle = frames[frames.length >> 1];
	const up = sub(middle.head.p, middle.chest.p);
	for (const k of [0, 2]) {
		const extra = 0.16 * Math.sign(up[k]) * Math.min(1, Math.abs(up[k]) * 4);
		if (extra > 0) high[k] += extra;
		else low[k] += extra;
	}
	const size = sub(high, low);
	return { centre: mixVector(low, high, 0.5), distance: Math.max(1, Math.max(size[1] * 1.12, Math.hypot(size[0], size[2]) * 0.86) + 0.32) * 2.3 * room, turn: turnTo, tilt };
};
export const sample = (data, clip) => Array.from({ length: Math.ceil(clip.count / 6) }, (_, i) => data.frame(clip, i * 6));

export const createCamera = canvas => {
	const camera = { now: { centre: [0, 0.85, 0], distance: 5, turn: 0.4, tilt: 0.1 }, goal: { centre: [0, 0.85, 0], distance: 5, turn: 0.4, tilt: 0.1 }, turned: 0, tilted: 0 };
	camera.go = view => {
		camera.goal = view;
		camera.turned = camera.tilted = 0;
	};
	camera.step = dt => {
		const k = 1 - Math.exp(-dt * 5);
		const { now, goal } = camera;
		camera.now = {
			centre: mixVector(now.centre, goal.centre, k),
			distance: mix(now.distance, goal.distance, k),
			turn: mix(now.turn, goal.turn + camera.turned, Math.min(1, k * 1.4)),
			tilt: mix(now.tilt, clamp(goal.tilt + camera.tilted, -0.02, 1.35), k),
			shiftX: mix(now.shiftX ?? 0, goal.shiftX ?? 0, k),
			shiftY: mix(now.shiftY ?? 0, goal.shiftY ?? 0, k),
		};
		return camera.now;
	};
	canvas.addEventListener('pointerdown', e => canvas.setPointerCapture(e.pointerId));
	canvas.addEventListener('pointermove', e => {
		if (!e.buttons) return;
		camera.turned -= e.movementX * 0.008;
		camera.tilted += e.movementY * 0.005;
	});
	return camera;
};
export const fit = canvas => {
	const ratio = Math.min(devicePixelRatio || 1, 2);
	const [width, height] = [Math.round(canvas.clientWidth * ratio), Math.round(canvas.clientHeight * ratio)];
	if (width && height && (canvas.width !== width || canvas.height !== height)) [canvas.width, canvas.height] = [width, height];
	return [width, height];
};
