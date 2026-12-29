"""Tkinter interface for the Windows CEPT importer."""

from __future__ import annotations

from pathlib import Path
from queue import Empty, SimpleQueue
from threading import Thread
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from tkinter.scrolledtext import ScrolledText
from typing import Callable, TYPE_CHECKING

from import_cept import DATABASE_NAME, PACKAGE_ROOT, SD_DATA_FOLDER, destination_folder

if TYPE_CHECKING:
    from import_cept import ImportResult

ImportFunction = Callable[
    [Path, Path, bool, Callable[[int, int], None]], "ImportResult"
]


class ImportWindow:
    def __init__(self, root: tk.Tk, import_pdf: ImportFunction) -> None:
        self.root = root
        self.import_pdf = import_pdf
        self.messages: SimpleQueue[tuple[int, int] | ImportResult | Exception] = (
            SimpleQueue()
        )
        self.busy = False
        self.pdf = tk.StringVar(root)
        self.folder = tk.StringVar(root, str(PACKAGE_ROOT))
        self.strict = tk.BooleanVar(root)
        self.status = tk.StringVar(root, "Bereit")

        root.title("CEPT-Listenimport")
        root.geometry("740x525")
        root.minsize(630, 440)
        root.columnconfigure(0, weight=1)
        root.rowconfigure(0, weight=1)
        form = ttk.Frame(root, padding=22)
        form.grid(sticky="nsew")
        form.columnconfigure(1, weight=1)
        form.rowconfigure(7, weight=1)
        ttk.Label(form, text="CEPT-Listenimport", font=("Segoe UI", 17, "bold")).grid(
            row=0, column=0, columnspan=3, sticky="w", pady=(0, 20)
        )

        self.inputs = self.path_row(form, 1, "CEPT-PDF", self.pdf, self.choose_pdf)
        self.inputs += self.path_row(
            form, 2, "SD- oder Paketordner", self.folder, self.choose_folder
        )
        ttk.Label(
            form,
            text=f"Das Stammverzeichnis der microSD oder den Paketordner wählen. "
            f"Die Datendatei kommt nach {SD_DATA_FOLDER.as_posix()}/.",
            wraplength=480,
        ).grid(row=3, column=1, columnspan=2, sticky="w", pady=(0, 8))
        strict = ttk.Checkbutton(
            form,
            text="Datendatei nur ohne Prüfhinweise schreiben",
            variable=self.strict,
        )
        strict.grid(row=4, column=1, columnspan=2, sticky="w")
        self.inputs.append(strict)

        actions = ttk.Frame(form)
        actions.grid(row=5, column=0, columnspan=3, sticky="ew", pady=(14, 8))
        actions.columnconfigure(0, weight=1)
        ttk.Label(actions, textvariable=self.status).grid(row=0, column=0, sticky="w")
        self.import_button = ttk.Button(actions, text="Importieren", command=self.start)
        self.import_button.grid(row=0, column=1, sticky="e")
        self.inputs.append(self.import_button)
        self.progress = ttk.Progressbar(form, mode="determinate", maximum=100)
        self.progress.grid(row=6, column=0, columnspan=3, sticky="ew", pady=(0, 12))

        report_frame = ttk.LabelFrame(form, text="Importbericht", padding=7)
        report_frame.grid(row=7, column=0, columnspan=3, sticky="nsew")
        report_frame.columnconfigure(0, weight=1)
        report_frame.rowconfigure(0, weight=1)
        self.report = ScrolledText(
            report_frame,
            height=8,
            width=48,
            wrap="word",
            state="disabled",
            font="TkTextFont",
            padx=6,
            pady=5,
        )
        self.report.grid(row=0, column=0, sticky="nsew")
        self.inputs[0].focus_set()

    @staticmethod
    def path_row(
        parent: ttk.Frame,
        row: int,
        title: str,
        value: tk.StringVar,
        browse: Callable[[], None],
    ) -> list[ttk.Widget]:
        ttk.Label(parent, text=title).grid(
            row=row, column=0, sticky="w", padx=(0, 12), pady=(0, 8)
        )
        field = ttk.Entry(parent, textvariable=value)
        field.grid(row=row, column=1, sticky="ew", pady=(0, 8))
        button = ttk.Button(parent, text="Durchsuchen …", command=browse)
        button.grid(row=row, column=2, sticky="e", padx=(8, 0), pady=(0, 8))
        return [field, button]

    def choose_pdf(self) -> None:
        path = filedialog.askopenfilename(
            parent=self.root,
            title="CEPT-PDF auswählen",
            filetypes=[("PDF-Dokumente", "*.pdf"), ("Alle Dateien", "*.*")],
            initialdir=str(Path(self.pdf.get()).expanduser().parent),
        )
        if path:
            self.pdf.set(path)

    def choose_folder(self) -> None:
        path = filedialog.askdirectory(
            parent=self.root,
            title="microSD-Laufwerk oder Paketordner auswählen",
            initialdir=self.folder.get(),
            mustexist=True,
        )
        if path:
            self.folder.set(path)

    def write_report(self, text: str) -> None:
        self.report.configure(state="normal")
        self.report.delete("1.0", "end")
        self.report.insert("1.0", text)
        self.report.configure(state="disabled")

    def show_error(self, message: str) -> None:
        self.status.set("Import fehlgeschlagen")
        self.write_report(message)

    def start(self) -> None:
        if self.busy:
            return
        if not self.pdf.get().strip() or not self.folder.get().strip():
            self.show_error("Bitte eine PDF und einen Zielordner auswählen.")
            return
        try:
            pdf = Path(self.pdf.get().strip()).expanduser().resolve()
            if not pdf.is_file():
                self.show_error(f"Die PDF wurde nicht gefunden.\n\n{pdf}")
                return
            folder = destination_folder(Path(self.folder.get().strip()))
            output = folder / DATABASE_NAME
            if folder.exists() and not folder.is_dir():
                self.show_error(f"Der Zielpfad ist kein Ordner.\n\n{folder}")
                return
            if output.exists() and not messagebox.askyesno(
                "Vorhandene Datei ersetzen?",
                f"Soll der Import diese Datendatei ersetzen?\n\n{output}",
                parent=self.root,
            ):
                return
        except (OSError, ValueError) as error:
            self.show_error(str(error))
            return

        self.busy = True
        for widget in self.inputs:
            widget.state(["disabled"])
        self.write_report("")
        self.status.set("PDF wird geöffnet …")
        self.progress.configure(mode="indeterminate", value=0)
        self.progress.start(16)
        Thread(
            target=self.worker,
            args=(self.import_pdf, self.messages, pdf, output, self.strict.get()),
            name="cept-import",
        ).start()
        self.root.after(70, self.poll)

    @staticmethod
    def worker(
        import_pdf: ImportFunction,
        messages: SimpleQueue,
        pdf: Path,
        output: Path,
        strict: bool,
    ) -> None:
        try:
            result = import_pdf(
                pdf, output, strict, lambda page, total: messages.put((page, total))
            )
        except Exception as error:
            messages.put(error)
        else:
            messages.put(result)

    def poll(self) -> None:
        try:
            while True:
                message = self.messages.get_nowait()
                if isinstance(message, tuple):
                    page, total = message
                    self.progress.stop()
                    self.progress.configure(
                        mode="determinate", maximum=total, value=page
                    )
                    self.status.set(
                        f"PDF-Seite {page} von {total}"
                        if page < total
                        else "Länderdaten werden geprüft …"
                    )
                    continue

                self.progress.stop()
                self.busy = False
                for widget in self.inputs:
                    widget.state(["!disabled"])
                if isinstance(message, Exception):
                    self.progress.configure(mode="determinate", value=0)
                    self.show_error(str(message) or type(message).__name__)
                else:
                    self.progress.configure(mode="determinate", maximum=100, value=100)
                    self.show_result(message)
                return
        except Empty:
            self.root.after(70, self.poll)

    def show_result(self, result: ImportResult) -> None:
        if result.written:
            self.status.set(
                "Import abgeschlossen"
                if not result.warnings
                else "Import mit Prüfhinweisen abgeschlossen"
            )
            database = f"Datendatei\n{result.database}"
        else:
            self.status.set("Datenexport wegen Prüfhinweisen übersprungen")
            database = f"Vorgesehene Datendatei\n{result.database}"
        summary = f"Ausgabe vom {result.edition}\n{result.entries} Länder und Regionen · {len(result.warnings)} Prüfhinweise"
        report = f"Gespeicherter Prüfbericht\n{result.report}"
        sections = [summary, database, report]
        if result.warnings:
            sections.append("\n".join(result.warnings))
        self.write_report("\n\n".join(sections))


def run(import_pdf: ImportFunction) -> None:
    try:
        root = tk.Tk()
    except tk.TclError as error:
        raise SystemExit(f"Tkinter konnte nicht gestartet werden. {error}") from None
    ImportWindow(root, import_pdf)
    root.mainloop()
