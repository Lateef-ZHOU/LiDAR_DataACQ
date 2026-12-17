// One policy for native HTML selects. An empty list is genuinely empty.
// Keep a still-valid choice by ID, otherwise the browser uses the first item.
export function comboBox(select, { opaque = false } = {}) {
    let items = [];
    const selected = () => items[select.selectedIndex];
    const syncTitle = () => { select.title = selected()?.label ?? ""; };
    select.addEventListener("change", syncTitle);
    function choose(id) {
        const index = id == null ? -1 : items.findIndex(item => item.id === String(id));
        select.selectedIndex = index >= 0 ? index : (items.length ? 0 : -1);
        syncTitle();
    }
    function setOptions(options) {
        const next = options.map(({ id, label }) => ({ id: String(id), label: String(label) }));
        if (next.length === items.length && next.every(({ id, label }, i) => id === items[i].id && label === items[i].label)
            && select.options.length === next.length) return;
        const previous = selected()?.id;
        items = next;
        select.replaceChildren(...items.map(({ id, label }, index) => {
            const option = new Option(label, opaque ? String(index) : id, index === 0);
            option.title = label;
            return option;
        }));
        choose(previous);
    }
    return { selected, choose, setOptions };
}
