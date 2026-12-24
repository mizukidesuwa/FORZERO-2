export function driveFixedCourse(trial, { along, clamp, plannedSpeed }, { maxSpeed = 10.8, limitSeconds = 110 } = {}) {
  while (trial.phase === 'count') trial.step();
  let nearest = 0;
  if(trial.practice?.fromGate) {
    const from=trial.event.gates[trial.practice.fromGate].distance;
    nearest=trial.event.path.rows.findIndex(row=>row.distance>=from);
  }
  const { event } = trial;
  const path = event.path;
  for (let tick = 0; tick < 120 * limitSeconds && trial.phase === 'race'; tick++) {
    const rider = trial.rider;
    let distance = Infinity;
    for (let i = Math.max(0, nearest - 7); i < Math.min(path.rows.length, nearest + 76); i++) {
      const [x, , z] = path.rows[i].p;
      const deviation = (rider.position[0] - x) ** 2 + (rider.position[2] - z) ** 2;
      if (deviation < distance) {
        distance = deviation;
        nearest = i;
      }
    }
    const progress = path.rows[nearest].distance;
    const lookahead = clamp(1.7 + rider.speed * 0.29, 1.85, 5.8);
    const goal = along(path, Math.min(event.length, progress + lookahead));
    const delta = Math.atan2(goal[2] - rider.position[2], goal[0] - rider.position[0]) - rider.heading - rider.yawRate * 0.085;
    const heading = Math.atan2(Math.sin(delta), Math.cos(delta));
    const speed = Math.min(maxSpeed, plannedSpeed(event, progress + 0.65), Math.abs(heading) > 0.75 ? 5.4 : Math.abs(heading) > 0.38 ? 7.9 : maxSpeed);
    trial.step({ gas: rider.speed < speed - 0.06, brake: rider.speed > speed + 0.32, left: heading < -0.025, right: heading > 0.025 });
  }
  return trial.lastRun;
}
