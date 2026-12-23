.pragma library
// The menu bar clock's text (Settings > Menu Bar > Clock Options…). `o`: ShellSettings' clock* values.
// macOS: "Wed Dec 23  5:48 PM"; two spaces between date and time.

function pad(n) { return (n < 10 ? "0" : "") + n }

function time(h, m, s, o) {
    const hour = o.clock24h ? pad(h) : String(h % 12 || 12)
    return hour + ":" + pad(m) + (o.clockSeconds ? ":" + pad(s) : "") + (o.clockAmPm && !o.clock24h ? (h < 12 ? " AM" : " PM") : "")
}

// the Qt date format in front of it, "" = no date
function dateFormat(o) { return [o.clockDay ? "ddd" : "", o.clockDate ? "MMM d" : ""].filter((p) => p).join(" ") }

function text(date, h, m, s, o) { return (date ? date + "  " : "") + time(h, m, s, o) }
