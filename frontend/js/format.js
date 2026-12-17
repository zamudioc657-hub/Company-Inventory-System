// Friendly date/time formatting shared by every page.
// Backend timestamps look like "2026-12-10 15:45:30" (or ISO "2026-12-10T15:45:30").
// They are formatted from their own components, so no time-zone shifting
// happens; anything unrecognised is shown unchanged.
window.Fmt = (function () {
    const MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    const PATTERN =
        /^(\d{4})-(\d{2})-(\d{2})(?:[ T](\d{2}):(\d{2})(?::(\d{2}))?)?/;

    function parts(value) {
        if (value === null || value === undefined || value === "") return null;
        const m = PATTERN.exec(String(value));
        if (!m) return null;
        const month = Number(m[2]);
        if (month < 1 || month > 12) return null;
        return {
            year: m[1], month, day: Number(m[3]),
            hasTime: m[4] !== undefined,
            hour: m[4] === undefined ? 0 : Number(m[4]),
            minute: m[5] === undefined ? "00" : m[5]
        };
    }

    function datePart(p) {
        // Non-breaking spaces keep a date on one line inside narrow columns.
        return `${MONTHS[p.month - 1]} ${p.day}, ${p.year}`;
    }

    function timePart(p) {
        const suffix = p.hour >= 12 ? "PM" : "AM";
        return `${p.hour % 12 || 12}:${p.minute} ${suffix}`;
    }

    // "Dec 10, 2026"
    function date(value, empty) {
        const p = parts(value);
        if (!p) return value ? String(value) : (empty === undefined ? "-" : empty);
        return datePart(p);
    }

    // "Dec 10, 2026, 3:45 PM" (date only when the value has no time)
    function dateTime(value, empty) {
        const p = parts(value);
        if (!p) return value ? String(value) : (empty === undefined ? "-" : empty);
        return p.hasTime ? `${datePart(p)}, ${timePart(p)}` : datePart(p);
    }

    // Formats a JavaScript Date for "Printed ..." / "Generated ..." lines.
    function now(d) {
        const x = d || new Date();
        return `${MONTHS[x.getMonth()]} ${x.getDate()}, ${x.getFullYear()}, ` +
            `${x.getHours() % 12 || 12}:${String(x.getMinutes()).padStart(2, "0")} ` +
            (x.getHours() >= 12 ? "PM" : "AM");
    }

    return { date, dateTime, now };
})();
