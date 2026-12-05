var windowMs = 60000;
var maxSampleGapMs = 7000; // same upper bound as the controller's counter interval
function validRate(value) {
    return typeof value === "number" && Number.isFinite(value) && value >= 0 ? value : null;
}
// Compatibility helper for display strings; live chart uses unrounded numeric rates.
function bytesPerSecond(text) {
    const match = /^\s*(\d+(?:[.,]\d+)?)\s*(Б|КБ|МБ|ГБ|B|KB|MB|GB)\/(?:с|s)\s*$/i.exec(String(text));
    if (!match) return null;
    const scale = { 'Б': 1, 'КБ': 1000, 'МБ': 1000000, 'ГБ': 1000000000, 'B': 1, 'KB': 1000, 'MB': 1000000, 'GB': 1000000000 };
    return validRate(Number(match[1].replace(',', '.')) * scale[match[2].toUpperCase()]);
}
function trim(samples, now) {
    if (samples.length && now < samples[samples.length-1].time) return [];
    return samples.filter(s => now-s.time < windowMs);
}
function appendRaw(samples, down, up, now) {
    const data = trim(samples, now);
    if (data.length && data[data.length-1].time === now) data.pop();
    return data.slice(-119).concat([{time:now, down:validRate(down), up:validRate(up)}]);
}
function append(samples, down, up, now) {
    return appendRaw(samples, bytesPerSecond(down), bytesPerSecond(up), now);
}
function scale(samples) {
    return samples.reduce((max, s) => Math.max(max, s.down || 0, s.up || 0), 1000);
}
function segments(samples, key) {
    const result = [];
    let segment = [];
    for (const sample of samples) {
        if (validRate(sample[key]) === null || (segment.length && sample.time-segment[segment.length-1].time > maxSampleGapMs)) {
            if (segment.length) result.push(segment);
            segment = [];
        }
        if (validRate(sample[key]) !== null) segment.push(sample);
    }
    if (segment.length) result.push(segment);
    return result;
}
