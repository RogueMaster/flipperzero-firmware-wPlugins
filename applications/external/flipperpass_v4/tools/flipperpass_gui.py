#!/usr/bin/env python3
"""Native GUI for the existing FlipperPass FPSI v1 protocol."""
import queue
import secrets
import string
import sys
import threading
import tkinter as tk
from tkinter import ttk

from flipperpass_usb_input import (
    HELLO_SIZE,
    LIMITS,
    MODE_PASSWORD,
    MODE_RECORD,
    make_frame,
    parse_hello,
    printable_ascii,
    record_payload,
    main as cli_main,
)


def pairing_secret(text):
    code = text.replace(" ", "").replace("-", "")
    if len(code) != 32 or any(c not in string.hexdigits for c in code):
        raise ValueError("Enter all 32 hexadecimal characters from Flipper.")
    return bytes.fromhex(code)


def generate_password(length=32):
    if not 16 <= length <= LIMITS[2]:
        raise ValueError("Password length must be 16–64.")
    groups = (
        string.ascii_lowercase,
        string.ascii_uppercase,
        string.digits,
        "!@#$%&*+-_",
    )
    alphabet = "".join(groups)
    while True:
        password = "".join(secrets.choice(alphabet) for _ in range(length))
        if all(any(c in group for c in password) for group in groups):
            return password


def transfer(
    serial_factory, port, secret, mode, payload, stop, notify, hold_seconds=60
):
    """Send exactly one FPSI frame; keep the selected port open for local review.

    The protocol has no authenticated receipt: 'sent' is not 'saved'.
    No port is opened or probed without an explicit user action.
    """
    if stop.is_set():
        return False
    with serial_factory(port, 115200, timeout=3, write_timeout=3) as connection:
        if stop.is_set():
            return False
        connection.reset_input_buffer()
        if connection.write(b"?\n") != 2:
            raise OSError("Incomplete handshake")
        connection.flush()
        session_id = parse_hello(connection.read(HELLO_SIZE), mode)
        if stop.is_set():
            return False
        frame = make_frame(secret, session_id, mode, payload)
        # Python does not guarantee erasure of immutable strings/bytes.
        secret = payload = None
        if stop.is_set():
            return False
        if connection.write(frame) != len(frame):
            raise OSError("Incomplete frame")
        connection.flush()
        frame = None
        notify("sent", None)
        stop.wait(hold_seconds)
    return True


class Desktop:
    BG = "#17191c"
    PANEL = "#202328"
    FIELD = "#2b2e34"
    TEXT = "#f4f4f4"
    MUTED = "#b0b4bc"
    ORANGE = "#ff9f35"
    ERROR = "#ff8e88"

    def __init__(self, root, serial_factory, list_ports):
        self.root, self.serial_factory, self.list_ports = (
            root,
            serial_factory,
            list_ports,
        )
        self.messages = queue.Queue()
        self.stop_event = None
        self.busy = False
        self.sent = False
        self.closing = False
        self.ports = {}
        self.mode = tk.IntVar(value=MODE_RECORD)
        self.service = tk.StringVar()
        self.login = tk.StringVar()
        self.password = tk.StringVar()
        self.domain = tk.StringVar()
        self.code = tk.StringVar()
        self.port = tk.StringVar()
        self.show_password = tk.BooleanVar(value=False)
        self.status = tk.StringVar(
            value="Enter the record, then open Import from PC on your Flipper."
        )
        root.title("FlipperPass Desktop")
        root.configure(background=self.BG)
        root.geometry("660x650")
        root.minsize(570, 600)
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.style()
        self.build()
        self.refresh()
        self.root.after(70, self.poll)

    def style(self):
        s = ttk.Style(self.root)
        s.theme_use("clam")
        s.configure(
            ".", font=("TkDefaultFont", 10), background=self.BG, foreground=self.TEXT
        )
        s.configure("TFrame", background=self.BG)
        s.configure("Panel.TFrame", background=self.PANEL)
        s.configure("Panel.TLabel", background=self.PANEL, foreground=self.TEXT)
        s.configure("Muted.TLabel", background=self.BG, foreground=self.MUTED)
        s.configure("PanelMuted.TLabel", background=self.PANEL, foreground=self.MUTED)
        s.configure(
            "Hero.TLabel", background=self.BG, font=("TkDefaultFont", 20, "bold")
        )
        s.configure(
            "Section.TLabel", background=self.PANEL, font=("TkDefaultFont", 10, "bold")
        )
        s.configure(
            "TEntry",
            fieldbackground=self.FIELD,
            foreground=self.TEXT,
            insertcolor=self.TEXT,
            bordercolor="#42464e",
            padding=5,
        )
        s.map(
            "TEntry",
            fieldbackground=[("disabled", "#22252a")],
            foreground=[("disabled", "#888e96")],
            bordercolor=[("focus", self.ORANGE)],
        )
        s.configure(
            "TCombobox",
            fieldbackground=self.FIELD,
            background=self.FIELD,
            foreground=self.TEXT,
            arrowcolor=self.TEXT,
            padding=4,
        )
        s.map(
            "TCombobox",
            fieldbackground=[("readonly", self.FIELD), ("disabled", "#22252a")],
            foreground=[("readonly", self.TEXT)],
            selectbackground=[("readonly", self.FIELD)],
            selectforeground=[("readonly", self.TEXT)],
        )
        self.root.option_add("*TCombobox*Listbox.background", self.FIELD)
        self.root.option_add("*TCombobox*Listbox.foreground", self.TEXT)
        self.root.option_add("*TCombobox*Listbox.selectBackground", self.ORANGE)
        self.root.option_add("*TCombobox*Listbox.selectForeground", "#17191c")
        s.configure(
            "TButton",
            background="#363b43",
            foreground=self.TEXT,
            padding=(10, 6),
            borderwidth=0,
        )
        s.map(
            "TButton",
            background=[("active", "#474e58"), ("disabled", "#272a30")],
            foreground=[("disabled", "#777d86")],
        )
        s.configure(
            "Primary.TButton",
            background=self.ORANGE,
            foreground="#1b1b1b",
            font=("TkDefaultFont", 10, "bold"),
            padding=(12, 8),
        )
        s.map(
            "Primary.TButton",
            background=[("active", "#ffb65e"), ("disabled", "#55504a")],
            foreground=[("disabled", "#a9a09a")],
        )
        s.configure("TRadiobutton", background=self.PANEL, foreground=self.TEXT)
        s.configure("TCheckbutton", background=self.PANEL, foreground=self.TEXT)
        for name in ("TRadiobutton", "TCheckbutton"):
            s.map(
                name,
                background=[("active", self.PANEL)],
                foreground=[("disabled", self.MUTED)],
                indicatorcolor=[("selected", self.ORANGE)],
            )

    def build(self):
        outer = ttk.Frame(self.root, padding=(22, 16))
        outer.pack(fill="both", expand=True)
        outer.columnconfigure(0, weight=1)
        ttk.Label(outer, text="FlipperPass Desktop", style="Hero.TLabel").grid(
            row=0, column=0, sticky="w"
        )
        ttk.Label(
            outer,
            text="Secure USB import  ·  FPSI v1  ·  Local only",
            style="Muted.TLabel",
        ).grid(row=1, column=0, sticky="w", pady=(1, 13))

        record = ttk.Frame(outer, style="Panel.TFrame", padding=(14, 11))
        record.grid(row=2, column=0, sticky="ew", pady=(0, 10))
        record.columnconfigure(1, weight=1)
        ttk.Label(record, text="Record", style="Section.TLabel").grid(
            row=0, column=0, sticky="w"
        )
        modes = ttk.Frame(record, style="Panel.TFrame")
        modes.grid(row=0, column=1, columnspan=2, sticky="e")
        self.mode_widgets = [
            ttk.Radiobutton(
                modes,
                text="New record",
                variable=self.mode,
                value=MODE_RECORD,
                command=self.update_controls,
            ),
            ttk.Radiobutton(
                modes,
                text="Password only",
                variable=self.mode,
                value=MODE_PASSWORD,
                command=self.update_controls,
            ),
        ]
        for w in self.mode_widgets:
            w.pack(side="left", padx=(8, 0))

        def entry(row, label, value, **kw):
            ttk.Label(record, text=label, style="Panel.TLabel").grid(
                row=row, column=0, sticky="w", pady=4
            )
            e = ttk.Entry(record, textvariable=value, **kw)
            e.grid(row=row, column=1, columnspan=2, sticky="ew", padx=(12, 0), pady=4)
            return e

        self.record_fields = [
            entry(1, "Service", self.service),
            entry(2, "Login", self.login),
            entry(3, "Domain", self.domain),
        ]
        ttk.Label(record, text="Password", style="Panel.TLabel").grid(
            row=4, column=0, sticky="w", pady=4
        )
        self.password_entry = ttk.Entry(record, textvariable=self.password, show="*")
        self.password_entry.grid(row=4, column=1, sticky="ew", padx=(12, 8), pady=4)
        self.generate_btn = ttk.Button(
            record, text="Generate 32", command=self.generate
        )
        self.generate_btn.grid(row=4, column=2, sticky="e", pady=4)
        self.show_btn = ttk.Checkbutton(
            record,
            text="Show password",
            variable=self.show_password,
            command=self.toggle_password,
        )
        self.show_btn.grid(row=5, column=1, sticky="w", padx=(12, 0))
        self.limits = ttk.Label(
            record,
            text="ASCII: service 32 · login/domain 48 · password 64",
            style="PanelMuted.TLabel",
        )
        self.limits.grid(row=6, column=0, columnspan=3, sticky="w", pady=(5, 0))

        connection = ttk.Frame(outer, style="Panel.TFrame", padding=(14, 11))
        connection.grid(row=3, column=0, sticky="ew", pady=(0, 10))
        connection.columnconfigure(1, weight=1)
        ttk.Label(connection, text="Secure connection", style="Section.TLabel").grid(
            row=0, column=0, columnspan=3, sticky="w", pady=(0, 5)
        )
        self.instructions = ttk.Label(
            connection,
            style="PanelMuted.TLabel",
            wraplength=545,
            text="1. Turn off Bluetooth and close qFlipper. Open Import from PC.\n"
            "2. Enter the code, press OK Connect on Flipper, then refresh ports.\n"
            "3. Select the second Flipper serial port and send.",
        )
        self.instructions.grid(row=1, column=0, columnspan=3, sticky="ew", pady=(0, 8))
        ttk.Label(connection, text="Pairing code", style="Panel.TLabel").grid(
            row=2, column=0, sticky="w"
        )
        self.code_entry = ttk.Entry(connection, textvariable=self.code, show="*")
        self.code_entry.grid(
            row=2, column=1, columnspan=2, sticky="ew", padx=(12, 0), pady=4
        )
        ttk.Label(connection, text="USB port", style="Panel.TLabel").grid(
            row=3, column=0, sticky="w"
        )
        self.port_combo = ttk.Combobox(
            connection, textvariable=self.port, state="readonly", width=28
        )
        self.port_combo.grid(row=3, column=1, sticky="ew", padx=(12, 8), pady=4)
        self.refresh_btn = ttk.Button(connection, text="Refresh", command=self.refresh)
        self.refresh_btn.grid(row=3, column=2, pady=4)

        actions = ttk.Frame(outer)
        actions.grid(row=4, column=0, sticky="ew", pady=(0, 8))
        actions.columnconfigure(0, weight=1)
        self.send_btn = ttk.Button(
            actions,
            text="Send encrypted record",
            style="Primary.TButton",
            command=self.send,
        )
        self.send_btn.grid(row=0, column=0, sticky="ew", padx=(0, 8))
        self.cancel_btn = ttk.Button(
            actions, text="Close transfer", command=self.cancel, state="disabled"
        )
        self.cancel_btn.grid(row=0, column=1, sticky="e")
        self.status_label = tk.Label(
            outer,
            textvariable=self.status,
            fg=self.MUTED,
            bg=self.BG,
            justify="left",
            anchor="w",
            wraplength=600,
        )
        self.status_label.grid(row=5, column=0, sticky="ew")
        outer.bind(
            "<Configure>",
            lambda e: self.status_label.configure(wraplength=max(200, e.width - 44)),
        )
        self.update_controls()
        self.service_entry = self.record_fields[0]
        self.service_entry.focus_set()

    def update_controls(self):
        record = self.mode.get() == MODE_RECORD
        for widget in self.record_fields:
            widget.configure(state="normal" if record and not self.busy else "disabled")
        for widget in self.mode_widgets + [
            self.password_entry,
            self.code_entry,
            self.generate_btn,
            self.show_btn,
            self.refresh_btn,
            self.send_btn,
        ]:
            widget.configure(state="disabled" if self.busy else "normal")
        self.port_combo.configure(state="disabled" if self.busy else "readonly")
        self.cancel_btn.configure(state="normal" if self.busy else "disabled")
        self.send_btn.configure(
            text="Send encrypted record" if record else "Send encrypted password"
        )
        target = (
            "Import from PC" if record else "USB in the password field of a new record"
        )
        self.instructions.configure(
            text=f"1. Turn off Bluetooth and close qFlipper. Open {target}.\n"
            "2. Enter the code, press OK Connect on Flipper, then refresh ports.\n"
            "3. Select the second Flipper serial port and send."
        )
        self.cancel_btn.configure(
            text="Close after review" if self.sent else "Cancel transfer"
        )

    def set_status(self, text, error=False):
        self.status.set(text)
        self.status_label.configure(fg=self.ERROR if error else self.MUTED)

    def toggle_password(self):
        self.password_entry.configure(show="" if self.show_password.get() else "*")

    def generate(self):
        self.password.set(generate_password())
        self.set_status(
            "Generated a 32-character password. It was not copied to the clipboard."
        )

    def refresh(self):
        if self.busy:
            return
        selected = self.ports.get(self.port.get())
        try:
            self.ports = {
                f"{item.device} — {item.description}": item.device
                for item in self.list_ports()
            }
        except Exception:
            self.ports = {}
            self.set_status("Unable to list serial ports.", True)
        self.port_combo.configure(values=list(self.ports))
        existing = next(
            (name for name, device in self.ports.items() if device == selected), ""
        )
        self.port.set(existing)
        if not self.ports:
            self.set_status(
                "No serial ports detected. Press OK Connect on Flipper, then Refresh."
            )

    def send(self):
        if self.busy:
            return
        try:
            mode = self.mode.get()
            port = self.ports.get(self.port.get())
            if not port:
                self.set_status(
                    "Choose the second Flipper serial port after pressing OK Connect.",
                    True,
                )
                return
            secret = pairing_secret(self.code.get())
            if mode == MODE_RECORD:
                payload = record_payload(
                    self.service.get(),
                    self.login.get(),
                    self.password.get(),
                    self.domain.get(),
                )
            else:
                payload = printable_ascii(self.password.get(), LIMITS[2], required=True)
        except (ValueError, UnicodeEncodeError):
            self.set_status(
                "Check the 32-character code and printable ASCII field lengths.", True
            )
            return
        self.busy, self.sent = True, False
        self.stop_event = threading.Event()
        self.clear()
        self.update_controls()
        self.set_status("Opening selected USB port…")
        threading.Thread(
            target=self.worker,
            args=(port, secret, mode, payload, self.stop_event),
            daemon=True,
        ).start()

    def worker(self, port, secret, mode, payload, stop):
        try:
            sent = transfer(
                self.serial_factory,
                port,
                secret,
                mode,
                payload,
                stop,
                lambda kind, value: self.messages.put((kind, value)),
            )
            self.messages.put(("closed", sent))
        except Exception as exc:
            # Never include exception text: third-party errors can contain input data.
            self.messages.put(("error", type(exc).__name__))

    def clear(self):
        for value in (self.service, self.login, self.domain, self.password, self.code):
            value.set("")
        self.show_password.set(False)
        self.toggle_password()

    def cancel(self):
        if self.stop_event:
            self.stop_event.set()
            self.set_status(
                "Closing USB. If review is still open, press Back on Flipper to cancel."
            )

    def poll(self):
        while True:
            try:
                kind, value = self.messages.get_nowait()
            except queue.Empty:
                break
            if kind == "sent":
                self.sent = True
                self.update_controls()
                self.set_status(
                    "Packet sent, not confirmed or saved. On Flipper press OK Review, "
                    "review all fields and Save. Keep USB connected until local review."
                )
            else:
                self.busy, self.sent = False, False
                self.stop_event = None
                self.update_controls()
                if kind == "error":
                    self.set_status(
                        f"Transfer failed ({value}). Check the port and Flipper screen; "
                        "start a new session and re-enter the record.",
                        True,
                    )
                elif value:
                    self.set_status(
                        "USB closed. Check the Flipper itself to verify whether you saved the record."
                    )
                else:
                    self.set_status("Cancelled before the encrypted frame was sent.")
        if not self.closing:
            self.root.after(70, self.poll)

    def close(self):
        self.closing = True
        if self.stop_event:
            self.stop_event.set()
        self.clear()
        self.root.destroy()


def main():
    if len(sys.argv) > 1:
        if sys.argv[1] == "--cli":
            sys.argv = [sys.argv[0]] + sys.argv[2:]
            cli_main()
            return
        if sys.argv[1:] == ["--help"]:
            print("flipperpass         Open the local desktop GUI")
            print("flipperpass --cli   Run the interactive FPSI command-line helper")
            return
        raise SystemExit("Unknown option. Run flipperpass --help.")
    try:
        import serial
        from serial.tools import list_ports
    except ImportError:
        raise SystemExit("Install dependencies using install-desktop.sh.") from None
    try:
        root = tk.Tk()
    except tk.TclError:
        raise SystemExit(
            "No usable graphical display. Use flipperpass --cli instead."
        ) from None
    Desktop(root, serial.Serial, list_ports.comports)
    root.mainloop()


if __name__ == "__main__":
    main()
