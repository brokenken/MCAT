// Colour reflects the last successful end-to-end HTTPS check, not TCP RTT.
function mix(a, b, t) {
    t = Math.max(0, Math.min(1, t));
    const rgb = a.map((v, i) => Math.round(v + (b[i] - v) * t));
    return "#" + rgb.map(v => ("0" + v.toString(16)).slice(-2)).join("").toUpperCase();
}
function color(online, delay) {
    if (!online || !Number.isFinite(delay) || delay < 0) return "#EF4444";
    if (delay <= 80) return "#22C55E";
    if (delay <= 250) return mix([34,197,94], [245,158,11], (delay-80)/170);
    if (delay < 600) return mix([245,158,11], [239,68,68], (delay-250)/350);
    return "#EF4444";
}
function description(online, delay) {
    if (!online || !Number.isFinite(delay) || delay < 0) return "HTTPS · соединение не подтверждено";
    return "HTTPS · " + delay + " мс · " + (delay <= 80 ? "Отлично" : delay <= 150 ? "Хорошо" : delay <= 250 ? "Средне" : delay < 600 ? "Высокая задержка" : "Очень высокая задержка");
}
