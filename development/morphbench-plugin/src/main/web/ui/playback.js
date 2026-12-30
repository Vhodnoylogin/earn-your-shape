/* Only the renderer interpolates. Every committed state comes from the same
 * sequence of C++ operations as offline replay, including meals and pauses. */
;(function (global) {
  "use strict";
  const duration = 8000;
  const tick = () => new Promise(resolve => requestAnimationFrame(resolve));
  const now = () => performance.now();
  const frame = (result, operation) => ({
    index: operation?.index ?? 0, pass: operation?.pass ?? 0,
    day: result.day, morphs: result.morphs
  });

  function distance(a, b) {
    let total = 0;
    for (const name of Object.keys(a)) total += Math.abs((b[name] ?? 0) - a[name]);
    for (const name of Object.keys(b)) if (!Object.hasOwn(a, name)) total += Math.abs(b[name]);
    return total;
  }

  function timeline(points) {
    if (points.length < 2) throw new Error("Добавьте хотя бы одно действие.");
    const spans = [];
    let total = 0;
    for (let i = 1; i < points.length; i++) {
      const from = points[i - 1], to = points[i];
      const travel = distance(from.morphs, to.morphs);
      total += travel;
      spans.push({from, to, travel, keys: [...new Set([...Object.keys(from.morphs), ...Object.keys(to.morphs)])]});
    }
    // Give ordered actions a quarter of the running time. Spend the rest
    // on actual changes, so a long plateau cannot bury a short reversal.
    let end = 0;
    for (const span of spans) {
      span.start = end;
      end += total ? .25 / spans.length + .75 * span.travel / total : 1 / spans.length;
      span.end = end;
    }
    spans.at(-1).end = 1;
    function sample(progress) {
      if (progress <= 0) return points[0];
      if (progress >= 1) return points.at(-1);
      let lo = 0, hi = spans.length - 1;
      while (lo < hi) {
        const mid = (lo + hi) >> 1;
        if (progress > spans[mid].end) lo = mid + 1;
        else hi = mid;
      }
      const {start, end, from, to, travel, keys} = spans[lo];
      const fraction = (progress - start) / (end - start);
      if (fraction >= 1) return to;
      // Soften long, isolated changes without pulsing at every small step.
      const t = end - start > .12 ? fraction * fraction * (3 - 2 * fraction) : fraction;
      const morphs = travel ? Object.create(null) : from.morphs;
      if (travel) {
        for (const key of keys) {
          const a = from.morphs[key] ?? 0, b = to.morphs[key] ?? 0;
          morphs[key] = a + (b - a) * t;
        }
      }
      return {index: to.index, pass: to.pass, day: from.day + (to.day - from.day) * fraction, morphs};
    }
    return {sample, changed: total > 0};
  }

  async function calculate(plan, signal, progress = () => {}) {
    const {simulation, steps, rows} = plan;
    const points = [frame(simulation.result)];
    // Probe each wait or journey from its own initial state. Probes
    // show grace, decay and saturation but never enter the committed trace.
    const budget = Math.max(1, Math.floor(120 / Math.max(1, steps.length)));
    let last = now(), done = 0, state = simulation.result.state;
    signal.throwIfAborted();
    for (const group of simulation.groups(steps)) {
      for (const result of group) {
        const step = steps[done], row = rows[done];
        if ((step.op === "advance" || step.op === "travel") && budget > 1) {
          const days = step.day - row.from;
          const intervals = Math.min(budget, 40, Math.ceil(days * 4));
          for (let i = 1; i < intervals; ++i) {
            const day = row.from + days * (i / intervals);
            if (day <= row.from || day >= step.day) continue;
            const sample = simulation.call(step.op, {...step, state, day});
            points.push(frame(sample, row));
            if (now() - last >= 12) {
              await tick();
              signal.throwIfAborted();
              last = now();
            }
          }
        }
        points.push(frame(result, row));
        state = result.state;
        done++;
      }
      if (now() - last >= 12) {
        progress(done / steps.length);
        await tick();
        signal.throwIfAborted();
        last = now();
      }
    }
    signal.throwIfAborted();
    return {simulation, track: timeline(points)};
  }

  async function play(track, draw, signal, {clock = now, next = tick, skip = () => false} = {}) {
    const started = clock();
    while (!skip()) {
      signal.throwIfAborted();
      await next();
      signal.throwIfAborted();
      const progress = Math.max(0, (clock() - started) / duration);
      if (progress >= 1 || skip()) break;
      // Backpressure from the host drops visual frames, never actions. The
      // caller will atomically apply the exact final pair once the loop ends.
      await draw(track.sample(progress), progress);
    }
    signal.throwIfAborted();
    return track.sample(1);
  }

  const api = {duration, timeline, calculate, play};
  global.LivingPhysiquePlayback = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
