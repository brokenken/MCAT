// The controller already reports speeds from Xray's outbound byte counters.
// Convert its displayed units to bytes/s. Invalid values represent a gap.
function bytesPerSecond(text) {
    const match = /^\s*(\d+(?:[.,]\d+)?)\s*(Б|КБ|МБ|ГБ|B|KB|MB|GB)\/(?:с|s)\s*$/i.exec(String(text));
    if (!match) return null;
    const number = Number(match[1].replace(',', '.'));
    const scale = { 'Б': 1, 'КБ': 1000, 'МБ': 1000000, 'ГБ': 1000000000, 'B': 1, 'KB': 1000, 'MB': 1000000, 'GB': 1000000000 };
    const result = number * scale[match[2].toUpperCase()];
    return Number.isFinite(result) && result >= 0 ? result : null;
}
function append(samples, down, up, now) {
    const previous = samples.length ? samples[samples.length - 1].time : now;
    const safe = now < previous ? [] : samples;
    return safe.filter(s => now - s.time < 60000).slice(-59)
        .concat([{ time: now, down: bytesPerSecond(down), up: bytesPerSecond(up) }]);
}
function scale(samples) {
    return samples.reduce((max, s) => Math.max(max, s.down || 0, s.up || 0), 1000);
}
