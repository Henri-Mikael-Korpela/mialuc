console.log("min, max:", smallest(1.5, -2.5), largest(1.5, -2.5));
console.log("clamp:", held(2.5), held(-2.5), held(0.5), held_int(50n));
console.log("abs:", magnitude(-2.5), magnitude(2.5), magnitude(-0), magnitude_int(-7n));
console.log("floor_int:", floored(2.5), floored(-2.5), floored(-3));
console.log("ceil_int:", ceiled(2.5), ceiled(-2.5), ceiled(3));
console.log("round_int:", rounded(2.5), rounded(-2.5), rounded(-2.6), rounded(0.49999999999999994));
console.log("lerp:", between(0.25), between(1.5));
console.log("smoothstep:", eased(0), eased(1.5), eased(2), eased(4));
console.log("Constants:", turn(180) === Math.PI, constants_agree());
