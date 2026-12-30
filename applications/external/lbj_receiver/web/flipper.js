/**
 * The little of the Flipper's RPC that is needed to put a file on its SD card,
 * over USB (Web Serial) or Bluetooth (Web Bluetooth). No dependencies.
 * Messages: https://github.com/flipperdevices/flipperzero-protobuf
 */

const TIMEOUT = 15000;
const CHUNK = 512;

/* PB.Main fields */
const COMMAND_ID = 1;
const COMMAND_STATUS = 2;
const HAS_NEXT = 3;
const WRITE_REQUEST = 11;
const DELETE_REQUEST = 12;
const MKDIR_REQUEST = 13;
const MD5SUM_REQUEST = 14;
const MD5SUM_RESPONSE = 15;
const RENAME_REQUEST = 30;

const STATUS_OK = 0;
const STATUS_EXIST = 6;
const STATUS_ALREADY_OPEN = 13;
const STATUS_TEXT = {
    5: "the SD card is not ready",
    6: "the file already exists",
    7: "the file or folder does not exist",
    9: "access denied",
    11: "internal storage error",
    13: "the file is in use",
};

const utf8 = new TextEncoder();
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

export function concat(...parts) {
    const all = new Uint8Array(parts.reduce((size, part) => size + part.length, 0));
    let at = 0;
    for(const part of parts) {
        all.set(part, at);
        at += part.length;
    }
    return all;
}

/* Protocol buffers, as far as they are used here */

function varint(value) {
    const out = [];
    while(value > 127) {
        out.push((value % 128) | 128);
        value = Math.floor(value / 128);
    }
    out.push(value);
    return Uint8Array.from(out);
}

const numberField = (field, value) => concat(varint(field * 8), varint(value));

function bytesField(field, value) {
    const bytes = typeof value === "string" ? utf8.encode(value) : value;
    return concat(varint(field * 8 + 2), varint(bytes.length), bytes);
}

/** [value, next position], or null when the data ends inside the number */
function readVarint(data, at) {
    let value = 0;
    let scale = 1;
    for(; at < data.length; at++) {
        value += (data[at] & 127) * scale;
        if(data[at] < 128) return [value, at + 1];
        scale *= 128;
    }
    return null;
}

function decode(data) {
    const fields = {};
    let at = 0;
    const next = () => {
        const read = readVarint(data, at);
        if(!read) throw new Error("The Flipper sent something unreadable");
        at = read[1];
        return read[0];
    };
    while(at < data.length) {
        const key = next();
        const field = Math.floor(key / 8);
        switch(key % 8) {
        case 0:
            fields[field] = next();
            break;
        case 1:
            at += 8;
            break;
        case 2: {
            const size = next();
            fields[field] = data.subarray(at, at + size);
            at += size;
            break;
        }
        case 5:
            at += 4;
            break;
        default:
            throw new Error("The Flipper sent something unreadable");
        }
    }
    return fields;
}

/**
 * Storage commands over a link {write(bytes), close(), ondata, onclose}.
 */
export class Flipper {
    constructor(link) {
        this.link = link;
        this.received = new Uint8Array(0);
        this.command = 0;
        this.waiting = null;
        link.ondata = (data) => this.#receive(data);
        link.onclose = () => this.#fail(new Error("The connection to the Flipper was lost"));
    }

    #fail(error) {
        this.waiting?.reject(error);
    }

    #receive(data) {
        this.received = concat(this.received, data);
        for(;;) {
            const read = readVarint(this.received, 0);
            if(!read || this.received.length < read[0] + read[1]) return;
            const end = read[0] + read[1];
            const message = this.received.slice(read[1], end);
            this.received = this.received.slice(end);
            try {
                const fields = decode(message);
                /* A command stopped halfway is answered under its own number too */
                if((fields[COMMAND_ID] ?? 0) === this.command && !fields[HAS_NEXT]) {
                    this.waiting?.resolve(fields);
                }
            } catch(error) {
                this.#fail(error);
            }
        }
    }

    /* Send the parts of one command and wait for the answer */
    async #ask(parts, onpart = () => {}) {
        this.command++;
        let timer;
        const answer = new Promise((resolve, reject) => {
            this.waiting = {resolve, reject};
        });
        answer.catch(() => {});
        let answered = false;
        answer.finally(() => (answered = true)).catch(() => {});
        try {
            for(let i = 0; i < parts.length && !answered; i++) {
                const message = concat(
                    numberField(COMMAND_ID, this.command),
                    i + 1 < parts.length ? numberField(HAS_NEXT, 1) : new Uint8Array(0),
                    parts[i]);
                await this.link.write(concat(varint(message.length), message));
                onpart(i + 1);
            }
            timer = setTimeout(
                () => this.#fail(new Error("The Flipper does not answer")), TIMEOUT);
            const fields = await answer;
            return {status: fields[COMMAND_STATUS] ?? STATUS_OK, fields};
        } finally {
            clearTimeout(timer);
            this.waiting = null;
        }
    }

    #check(what, status) {
        if(status !== STATUS_OK) {
            throw new Error(`${what}: ${STATUS_TEXT[status] ?? `error ${status}`}`);
        }
    }

    async makeFolder(path) {
        const {status} = await this.#ask([bytesField(MKDIR_REQUEST, bytesField(1, path))]);
        if(status !== STATUS_EXIST) this.#check(`Cannot create ${path}`, status);
    }

    async writeFile(path, data, onprogress) {
        const parts = [];
        for(let at = 0; at === 0 || at < data.length; at += CHUNK) {
            const file = bytesField(4, data.subarray(at, at + CHUNK));
            parts.push(bytesField(WRITE_REQUEST, concat(bytesField(1, path), bytesField(2, file))));
        }
        const {status} = await this.#ask(parts, (done) => onprogress?.(done / parts.length));
        this.#check(`Cannot write ${path}`, status);
    }

    async md5(path) {
        const {status, fields} =
            await this.#ask([bytesField(MD5SUM_REQUEST, bytesField(1, path))]);
        this.#check(`Cannot read ${path} back`, status);
        const sum = decode(fields[MD5SUM_RESPONSE] ?? new Uint8Array(0))[1];
        return new TextDecoder().decode(sum ?? new Uint8Array(0));
    }

    async remove(path) {
        const {status} = await this.#ask([bytesField(DELETE_REQUEST, bytesField(1, path))]);
        /* No such file is reported as OK */
        this.#check(`Cannot replace ${path}`, status);
    }

    async rename(from, to) {
        const {status} = await this.#ask(
            [bytesField(RENAME_REQUEST, concat(bytesField(1, from), bytesField(2, to)))]);
        this.#check(`Cannot create ${to}`, status);
    }

    async close() {
        this.link.onclose = null;
        await this.link.close();
    }
}

const FOLDER = "/ext/apps_data/lbj_receiver";

/**
 * Put the timetable where the app looks for it. The old one stays until the new
 * one has arrived whole.
 */
export async function installTimetable(flipper, table, md5, onprogress) {
    const fresh = `${FOLDER}/timetable.new`;
    const final = `${FOLDER}/timetable.bin`;

    await flipper.makeFolder("/ext/apps_data");
    await flipper.makeFolder(FOLDER);
    await flipper.writeFile(fresh, table, onprogress);
    if((await flipper.md5(fresh)) !== md5) {
        throw new Error("The timetable was damaged on its way. Please try again");
    }
    /* The app may be reading the old one at this moment */
    for(let attempt = 1;; attempt++) {
        try {
            await flipper.remove(final);
            break;
        } catch(error) {
            if(attempt === 5 || !error.message.includes(STATUS_TEXT[STATUS_ALREADY_OPEN])) {
                throw error;
            }
            await sleep(300);
        }
    }
    await flipper.rename(fresh, final);
}

/* USB: a serial port with a text console, which is switched to RPC */

const PROMPT = ">: ";
const START_RPC = "start_rpc_session";

export async function connectUsb(serial = navigator.serial) {
    const port = await serial.requestPort({
        filters: [{usbVendorId: 0x0483, usbProductId: 0x5740}],
    });
    try {
        await port.open({baudRate: 230400});
    } catch(error) {
        throw new Error("The port is in use: close qFlipper and other pages that use the Flipper");
    }

    const reader = port.readable.getReader();
    const writer = port.writable.getWriter();
    const link = {
        ondata: null,
        onclose: null,
        write: (data) => writer.write(data),
        async close() {
            await reader.cancel().catch(() => {});
            reader.releaseLock();
            await writer.close().catch(() => {});
            writer.releaseLock();
            await port.close().catch(() => {});
        },
    };

    /* Console text until the prompt, then the echo of the command up to its line
     * end; everything after that is RPC */
    let text = "";
    let expected = PROMPT;
    let found;
    const console_ = new Promise((resolve, reject) => {
        found = resolve;
        setTimeout(() => reject(new Error("No answer: unplug the Flipper and plug it in again")), 5000);
    });
    console_.catch(() => {});

    (async () => {
        try {
            for(;;) {
                const {value, done} = await reader.read();
                if(done) break;
                let rest = value;
                while(expected && rest.length) {
                    text += String.fromCharCode(rest[0]);
                    rest = rest.subarray(1);
                    if(!text.endsWith(expected)) continue;
                    text = "";
                    if(expected === PROMPT) {
                        expected = `${START_RPC}\r\n`;
                        await writer.write(utf8.encode(`${START_RPC}\r`));
                    } else {
                        expected = null;
                        found();
                    }
                }
                if(rest.length) link.ondata?.(rest);
            }
        } catch(error) {
            /* unplugged */
        }
        link.onclose?.();
    })();

    try {
        await console_;
    } catch(error) {
        await link.close();
        throw error;
    }
    return new Flipper(link);
}

/* Bluetooth */

const SERIAL_SERVICE = "8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000";
const FROM_FLIPPER = "19ed82ae-ed21-4c9d-4145-228e61fe0000";
const TO_FLIPPER = "19ed82ae-ed21-4c9d-4145-228e62fe0000";
const FLOW_CONTROL = "19ed82ae-ed21-4c9d-4145-228e63fe0000";
/* What fits into one packet on all systems */
const PACKET = 180;

export async function connectBluetooth(bluetooth = navigator.bluetooth) {
    const device = await bluetooth.requestDevice({
        /* Advertised by Flippers: 0x3080 and the colour of the case */
        filters: [0x3080, 0x3081, 0x3082, 0x3083].map((service) => ({services: [service]})),
        optionalServices: [SERIAL_SERVICE],
    });
    const gatt = await device.gatt.connect();
    const link = {ondata: null, onclose: null};

    let room = 0; /* in the Flipper's buffer */
    let roomChanged = () => {};
    let lost = false;
    device.addEventListener("gattserverdisconnected", () => {
        lost = true;
        roomChanged();
        link.onclose?.();
    });

    try {
        const service = await gatt.getPrimaryService(SERIAL_SERVICE);
        const from = await service.getCharacteristic(FROM_FLIPPER);
        const to = await service.getCharacteristic(TO_FLIPPER);
        const flow = await service.getCharacteristic(FLOW_CONTROL);

        from.addEventListener("characteristicvaluechanged", () => {
            const {buffer, byteOffset, byteLength} = from.value;
            link.ondata?.(new Uint8Array(buffer.slice(byteOffset, byteOffset + byteLength)));
        });
        let announced = false;
        flow.addEventListener("characteristicvaluechanged", () => {
            announced = true;
            room = flow.value.getUint32(0);
            roomChanged();
        });
        /* The first access starts the pairing and can fail because of it */
        try {
            await flow.startNotifications();
        } catch(error) {
            await sleep(1000);
            await flow.startNotifications();
        }
        await from.startNotifications();
        const value = await flow.readValue();
        if(!announced) room = value.getUint32(0);

        /* The Flipper announces room again only after its buffer was filled to the
         * last byte, so a packet ends exactly there */
        link.write = async (data) => {
            for(let at = 0; at < data.length;) {
                if(room === 0) {
                    await new Promise((resolve, reject) => {
                        const timer = setTimeout(
                            () => reject(new Error("The Flipper does not answer")), TIMEOUT);
                        roomChanged = () => {
                            clearTimeout(timer);
                            resolve();
                        };
                        if(lost || room) roomChanged();
                    });
                }
                if(lost) throw new Error("The connection to the Flipper was lost");
                const size = Math.min(PACKET, room, data.length - at);
                room -= size;
                await to.writeValueWithResponse(data.slice(at, at + size));
                at += size;
            }
        };
        link.close = async () => gatt.disconnect();
        return new Flipper(link);
    } catch(error) {
        gatt.disconnect();
        throw error;
    }
}
