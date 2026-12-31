import { add, aroundX, aroundY, aroundZ, axes, bone, carry, clamp, cross, dot, length, mixVector, multiply, quaternion, sub, transpose, turn, unit, without } from './math.js';
import { LOW_SEAT } from './pose.js';

export const DEGREES = Math.PI / 180;
export const ANGLES = [[-85, 35], [-60, 60], [-45, 45]];
export const BASES = { chair: 'SP - Classic', floor: 'SP - Classic', lying_back: 'SP - Classic', lying_front: 'SP - Classic', lying_side: 'SP - Classic', all_fours: 'SP - Doggy' };

export const createLegs = (data, h) => {
	const [half, thigh, shin, unitLength] = [0.05 * h, 0.245 * h, 0.24 * h, 0.51 * h];

	const frameOf = (posture, joints) => {
		const R = axes(joints.hips.q);
		if (posture.startsWith('lying')) {
			const z = unit([R[1][0], 0, R[1][2]]);
			const y = unit(without(R[2].map(x => -x), z));
			return [cross(y, z), y, z];
		}
		const x = unit([R[0][0], 0, R[0][2]]);
		return [x, [0, 1, 0], cross(x, [0, 1, 0])];
	};
	const root = (pose, side) => add(pose.hip, pose.frame[0], (side ? 1 : -1) * half);

	const leg = (pose, side) => {
		const S = root(pose, side);
		const foot = pose.feet[side];
		const reach = sub(foot.p, S);
		const d = clamp(length(reach), 0.03 * h, (thigh + shin) * 0.997);
		const e = unit(reach);
		const p = add(S, e, d);
		const along = (thigh ** 2 - shin ** 2 + d * d) / (2 * d);
		const aside = Math.sqrt(Math.max(thigh ** 2 - along * along, 0));
		let pole = without(foot.pole, e);
		if (length(pole) < 0.02) pole = without(pose.frame[1], e);
		pole = unit(pole);
		const knee = add(add(S, e, along), pole, aside);
		const [upper, lower] = [unit(sub(knee, S)), unit(sub(p, knee))];
		let front = without(sub(upper, lower), upper);
		front = length(front) > 0.05 ? unit(front) : unit(without(pole, upper));
		const N = bone(knee, p, carry(upper, lower, front));
		const A = foot.angles.map(x => x * DEGREES);
		return { S, p, knee, front, upper, N, R: multiply(N, multiply(aroundY(A[1]), multiply(aroundX(A[0]), aroundZ(A[2])))), kneeTurn: quaternion(bone(S, knee, front)) };
	};
	const anglesOf = (N, R) => {
		const C = multiply(transpose(N), R);
		return [Math.asin(clamp(-C[2][1], -1, 1)), Math.atan2(C[2][0], C[2][2]), Math.atan2(C[0][1], C[1][1])].map(x => x / DEGREES);
	};
	const inside = (F, v) => turn(transpose(F), v);

	const bodies = new Map();
	const body = (posture, from) => {
		const name = data.clips[`${posture}/${from}`] ? from : BASES[posture];
		const key = `${posture}/${name}`;
		if (!bodies.has(key)) {
			const joints = data.frame(data.clips[key], 0);
			bodies.set(key, { name, joints, frame: frameOf(posture, joints) });
		}
		return bodies.get(key);
	};

	const open = (posture, from, frame) => {
		const { joints, frame: F } = body(posture, from);
		const pose = { posture, frame: F, joints, hip: [...joints.hips.p], tilt: frame.hip / DEGREES, duration: frame.duration, feet: [] };
		if (posture === 'floor') pose.hip[1] = (frame.height || LOW_SEAT) * h;
		else if (posture === 'all_fours' && frame.height) pose.hip[1] = frame.height * h;
		frame.feet.forEach((foot, side) => {
			const world = v => add(pose.hip, turn(F, v), unitLength);
			pose.feet[side] = { p: world(foot.position), pole: sub(world(foot.knee), root(pose, side)), angles: [0, 0, 0] };
			pose.feet[side].angles = anglesOf(leg(pose, side).N, multiply(F, axes(foot.rotation)));
		});
		return pose;
	};
	const close = pose => ({
		duration: pose.duration,
		hip: pose.tilt * DEGREES,
		height: pose.posture === 'all_fours' || pose.posture === 'floor' ? pose.hip[1] / h : 0,
		feet: [0, 1].map(side => {
			const k = leg(pose, side);
			return {
				position: inside(pose.frame, sub(k.p, pose.hip)).map(x => x / unitLength),
				rotation: quaternion(multiply(transpose(pose.frame), k.R)),
				knee: inside(pose.frame, sub(k.knee, pose.hip)).map(x => x / unitLength),
			};
		}),
	});
	const joints = (pose, motion = 'none', seconds = 0) => {
		const j = { ...pose.joints, hips: { p: pose.hip, q: quaternion(multiply(axes(pose.joints.hips.q), aroundX(pose.tilt * DEGREES))) } };
		['L', 'R'].forEach((l, side) => {
			const k = leg(pose, side);
			let { p, R } = k;
			if (motion !== 'none' && seconds) {
				const a = 0.17 * Math.sin(seconds * 2 + (motion === 'kick' && side ? Math.PI : 0));
				const x = unit(cross(k.upper, k.front));
				const swing = v => add(add(v.map(c => c * Math.cos(a)), cross(x, v), Math.sin(a)), x, dot(x, v) * (1 - Math.cos(a)));
				p = add(k.knee, swing(sub(k.p, k.knee)));
				R = R.map(swing);
			}
			j[`knee${l}`] = { p: k.knee, q: k.kneeTurn };
			j[`foot${l}`] = { p, q: quaternion(R) };
		});
		return j;
	};
	const twin = (pose, side) => {
		const mirror = v => {
			const a = inside(pose.frame, v);
			a[0] *= -1;
			return turn(pose.frame, a);
		};
		const foot = pose.feet[side];
		pose.feet[1 - side] = { p: add(pose.hip, mirror(sub(foot.p, pose.hip))), pole: mirror(foot.pole), angles: [foot.angles[0], -foot.angles[1], -foot.angles[2]] };
	};
	const moveFoot = (pose, side, p) => {
		const foot = pose.feet[side];
		foot.p = p;
		foot.p = leg(pose, side).p;
		foot.p[1] = Math.max(foot.p[1], 0.026 * h);
	};
	const rest = (pose, side) => {
		const foot = pose.feet[side];
		foot.p[1] = 0.045 * h;
		foot.p = leg(pose, side).p;
		const k = leg(pose, side);
		let toes = k.R[2].map(x => -x);
		toes[1] = 0;
		if (length(toes) < 0.2) toes = [k.front[0], 0, k.front[2]];
		const z = unit(toes).map(x => -x);
		foot.angles = anglesOf(k.N, [cross([0, 1, 0], z), [0, 1, 0], z]).map((x, i) => clamp(x, ...ANGLES[i]));
	};
	const bendKnee = (pose, side, degrees) => {
		const k = leg(pose, side);
		const x = unit(cross(k.upper, k.front));
		const a = degrees * DEGREES;
		const v = sub(k.p, k.knee);
		const angles = [...pose.feet[side].angles];
		moveFoot(pose, side, add(k.knee, add(add(v.map(c => c * Math.cos(a)), cross(x, v), Math.sin(a)), x, dot(x, v) * (1 - Math.cos(a)))));
		pose.feet[side].angles = angles;
	};
	const crossing = pose => {
		const k = [leg(pose, 0), leg(pose, 1)];
		const points = (a, b) => [0, 0.17, 0.33, 0.5, 0.67, 0.83, 1].map(x => mixVector(a, b, x));
		const thighs = k.map(i => points(i.S, i.knee).slice(3));
		const shins = k.map(i => points(i.knee, i.p));
		return [[shins[0], shins[1], 0.04], [thighs[0], shins[1], 0.052], [thighs[1], shins[0], 0.052], [thighs[0], thighs[1], 0.062]].some(([a, b, r]) => a.some(x => b.some(y => length(sub(x, y)) < r * h)));
	};
	const lift = (pose, height) => {
		pose.hip[1] = (pose.posture === 'floor' ? clamp(height, 0.05, 0.25) : clamp(height, 0.13, 0.34)) * h;
	};
	return { leg, open, close, joints, twin, moveFoot, rest, bendKnee, crossing, lift, body, h };
};
