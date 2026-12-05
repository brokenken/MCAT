// Online means the engine has already confirmed a successful HTTPS probe.
// A missing RTT is a measurement issue, not a failed connection.
function mix(a, b, t) {
    t = Math.max(0, Math.min(1, t));
    const rgb = a.map((v, i) => Math.round(v + (b[i] - v) * t));
    return "#" + rgb.map(v => ("0" + v.toString(16)).slice(-2)).join("").toUpperCase();
}
function validDelay(delay) {
    return typeof delay === "number" && Number.isFinite(delay) && delay >= 0;
}
function color(online, delay) {
    if (!online) return "#EF4444";
    if (!validDelay(delay) || delay <= 80) return "#22C55E";
    if (delay <= 250) return mix([34,197,94], [245,158,11], (delay-80)/170);
    if (delay < 600) return mix([245,158,11], [240,93,56], (delay-250)/350);
    return "#F05D38"; // slow but confirmed; pure red is reserved for failure
}
function description(online, delay) {
    if (!online) return "HTTPS · соединение не подтверждено";
    if (!validDelay(delay)) return "HTTPS · подтверждено, задержка не измерена";
    return "HTTPS · " + delay + " мс · " + (delay <= 80 ? "Отлично" : delay <= 150 ? "Хорошо" : delay <= 250 ? "Средне" : delay < 600 ? "Высокая задержка" : "Очень высокая задержка");
}
