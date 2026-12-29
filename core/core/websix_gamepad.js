(function (read) {
    "use strict";
    if ("getGamepads" in navigator)
        return;
    let current = null;
    const now = performance.now.bind(performance);
    function notify(type, pad) {
        const event = new Event(type);
        Object.defineProperty(event, "gamepad", {value: pad});
        window.dispatchEvent(event);
    }
    function getGamepads() {
        const state = read();
        if (!state) {
            if (current) {
                const previous = current;
                current = null;
                previous.connected = false;
                notify("gamepaddisconnected", previous);
            }
            return [null, null, null, null];
        }
        const buttons = state.slice(4).map(value => ({value, pressed: value >= 0.5, touched: value > 0}));
        // a connected controller alone must not identify the user to a new site
        if (!current && !buttons.some(button => button.pressed))
            return [null, null, null, null];
        const first = !current;
        if (first)
            current = {id: "MFi Extended Gamepad", index: 0, mapping: "standard", connected: true};
        current.axes = state.slice(0, 4);
        current.buttons = buttons;
        current.timestamp = now();
        if (first)
            notify("gamepadconnected", current);
        return [current, null, null, null];
    }
    Object.defineProperty(navigator, "getGamepads", {value: getGamepads, configurable: true});
})
