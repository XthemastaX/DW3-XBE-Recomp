r"""The setup window: pick the disc images, Install, watch it go. Setup.bat starts it (no arguments):
    python\pythonw.exe -s -E tools\setup\setup_gui.py <game folder>
The work is setup.py's (in a thread); this shows its steps and messages. Each disc is checked as soon as it is picked
(discs.py), so a wrong release is named before anything starts."""
import os
import queue
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import discs  # noqa: E402
import setup  # noqa: E402
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'music'))
import import_dw4_music  # noqa: E402

TITLE = 'Dynasty Warriors 3 PC port - Setup'
OK, BAD, GREY = '#2e7d32', '#c62828', '#666666'


class Window:
    def __init__(self, game):
        self.game = os.path.abspath(game)
        self.q = queue.Queue()
        self.running = False
        self.xbox_ok = False
        self.xl_ok = True   # none picked: base game only
        self.jp_ok = True   # none picked: XL's text stays English with Japanese subtitles
        self.kr_ok = True   # none picked: no Korean language pack made
        self.dw4_ok = True   # none picked: no DW4 music for Battle music
        self.folder_bad = setup.folder_problem(self.game)

        r = self.root = tk.Tk()
        r.title(TITLE)
        r.minsize(720, 520)
        try:
            r.iconbitmap(default='')
        except tk.TclError:
            pass
        pad = dict(padx=12, pady=4)
        f = ttk.Frame(r, padding=12)
        f.pack(fill='both', expand=True)
        f.columnconfigure(1, weight=1)

        ttk.Label(f, text='Dynasty Warriors 3 PC port', font=('Segoe UI', 14, 'bold')).grid(
            row=0, column=0, columnspan=3, sticky='w')
        top = ttk.Frame(f)
        top.grid(row=1, column=0, columnspan=3, sticky='ew', pady=(0, 10))
        ttk.Label(top, text='Pick your disc images (.iso), then Install. They can be anywhere on your PC.',
                  foreground=GREY).pack(anchor='w')
        ttk.Label(top, text=f'The game installs into this folder:  {self.game}', wraplength=680,
                  justify='left').pack(anchor='w', pady=(4, 0))
        warning = setup.folder_warning(self.game)
        ttk.Label(top, text=self.folder_bad or warning or 'To install somewhere else, close this window, move the '
                  'whole folder there (any drive, any name) and run Setup.bat again.', wraplength=680, justify='left',
                  foreground=BAD if self.folder_bad or warning else GREY).pack(anchor='w')

        self.xbox, self.xl, self.jp = tk.StringVar(), tk.StringVar(), tk.StringVar()
        self.xbox_note, self.xl_note = tk.StringVar(value='Dynasty Warriors 3 (USA), original Xbox. Required.'), \
            tk.StringVar(value='Dynasty Warriors 3: Xtreme Legends (USA), PS2, SLUS-20617. Optional: the XL content.')
        self.jp_note = tk.StringVar(value='Shin Sangoku Musou 2 Moushouden (Japan), PS2, SLPM-65170. Optional, with '
                                          'the XL disc: XL\'s text in Japanese (Subtitles: Japanese).')
        self.kr, self.kr_note = tk.StringVar(), tk.StringVar(
            value='Jin Samguk Mussang 2 Maengjangjeon (Korea), PS2, SLPM-67550. Optional: the Korean language '
                  'pack (F1 > Language > Korean).')
        self.dw4, self.dw4_note = tk.StringVar(), tk.StringVar(
            value='Dynasty Warriors 4, original Xbox (its .iso or folder). Optional: DW4\'s music for the Mods '
                  'screen\'s Battle music (F2).')
        for row, label, var, note, pick in ((2, 'Xbox disc', self.xbox, self.xbox_note, self.pick_xbox),
                                            (4, 'XL disc', self.xl, self.xl_note, self.pick_xl),
                                            (7, 'Japanese XL', self.jp, self.jp_note, self.pick_jp),
                                            (10, 'Korean XL', self.kr, self.kr_note, self.pick_kr),
                                            (13, 'DW4 music', self.dw4, self.dw4_note, self.pick_dw4)):
            ttk.Label(f, text=label, width=12).grid(row=row, column=0, sticky='w')
            e = ttk.Entry(f, textvariable=var)
            e.grid(row=row, column=1, sticky='ew', padx=(0, 6))
            ttk.Button(f, text='Browse...', command=pick).grid(row=row, column=2)
            lbl = ttk.Label(f, textvariable=note, foreground=GREY, wraplength=600, justify='left')
            lbl.grid(row=row + 1, column=1, columnspan=2, sticky='w', pady=(0, 8))
            if row == 2:
                self.xbox_label = lbl
            elif row == 4:
                self.xl_label = lbl
            elif row == 7:
                self.jp_label = lbl
            elif row == 10:
                self.kr_label = lbl
            else:
                self.dw4_label = lbl
        self.clear_xl = ttk.Button(f, text='No XL (base game only)', command=self.no_xl)
        self.clear_xl.grid(row=6, column=1, sticky='w')
        ttk.Button(f, text='No Japanese text', command=self.no_jp).grid(row=9, column=1, sticky='w')
        ttk.Button(f, text='No Korean pack', command=self.no_kr).grid(row=12, column=1, sticky='w')
        dw4_buttons = ttk.Frame(f)
        dw4_buttons.grid(row=15, column=1, sticky='w')
        ttk.Button(dw4_buttons, text='No DW4 music', command=self.no_dw4).pack(side='left')
        ttk.Button(dw4_buttons, text='A folder of its files...', command=self.pick_dw4_folder).pack(side='left', padx=6)

        self.install = ttk.Button(f, text='Install', command=self.start, state='disabled')
        self.install.grid(row=16, column=2, sticky='e', pady=(10, 6))
        self.step = tk.StringVar(value='')
        ttk.Label(f, textvariable=self.step, font=('Segoe UI', 10, 'bold')).grid(row=16, column=0, columnspan=2,
                                                                                 sticky='w', pady=(10, 6))
        self.bar = ttk.Progressbar(f, maximum=100)
        self.bar.grid(row=17, column=0, columnspan=3, sticky='ew')
        self.log = tk.Text(f, height=8, wrap='word', state='disabled', font=('Consolas', 9), relief='flat',
                           background='#f4f4f4')
        self.log.grid(row=18, column=0, columnspan=3, sticky='nsew', pady=(8, 8))
        f.rowconfigure(18, weight=1)
        bottom = ttk.Frame(f)
        bottom.grid(row=19, column=0, columnspan=3, sticky='ew')
        self.play = ttk.Button(bottom, text='Start the game', command=self.start_game, state='disabled')
        self.play.pack(side='right')
        ttk.Button(bottom, text='Open folder', command=lambda: os.startfile(self.game)).pack(side='right', padx=6)
        ttk.Label(bottom, text='Settings: F1 in the game. Mods: F2.  Details: SETUP.txt, OPTIONS.md',
                  foreground=GREY).pack(side='left')
        r.protocol('WM_DELETE_WINDOW', self.close)
        r.after(100, self.poll)
        if os.path.exists(os.path.join(self.game, 'xl', 'runan', 'setup.json')):
            self.write('This folder has been set up before. Installing again replaces the game files (your saves and '
                       'settings stay).')

    # ---------------------------------------------------------------------------------------------- picking ---
    def browse(self, title):
        return filedialog.askopenfilename(title=title, filetypes=[('Disc images', '*.iso'), ('All files', '*.*')])

    def pick_xbox(self):
        p = self.browse('Dynasty Warriors 3 (USA) - Xbox disc image')
        if p:
            self.xbox.set(os.path.normpath(p))
            self.check(p, 'xbox')

    def pick_xl(self):
        p = self.browse('Dynasty Warriors 3: Xtreme Legends (USA) - PS2 disc image')
        if p:
            self.xl.set(os.path.normpath(p))
            self.check(p, 'xl')

    def pick_jp(self):
        p = self.browse('Shin Sangoku Musou 2 Moushouden (Japan) - PS2 disc image')
        if p:
            self.jp.set(os.path.normpath(p))
            self.check(p, 'jp')

    def pick_kr(self):
        p = self.browse('Jin Samguk Mussang 2 Maengjangjeon (Korea) - PS2 disc image')
        if p:
            self.kr.set(os.path.normpath(p))
            self.check(p, 'kr')

    def pick_dw4(self):
        p = self.browse('Dynasty Warriors 4 - Xbox disc image')
        if p:
            self.dw4.set(os.path.normpath(p))
            self.check(p, 'dw4')

    def pick_dw4_folder(self):
        p = filedialog.askdirectory(title='Dynasty Warriors 4 - the folder with its default.xbe and BGM folder')
        if p:
            self.dw4.set(os.path.normpath(p))
            self.check(p, 'dw4')

    def no_dw4(self):
        self.dw4.set('')
        self.dw4_ok = True
        self.note('dw4', 'None: no DW4 music (music already in music\\dw4 stays).', GREY)

    def no_kr(self):
        self.kr.set('')
        self.kr_ok = True
        self.note('kr', 'None: no Korean language pack made (one already in lang\\korean stays).', GREY)

    def no_xl(self):
        self.xl.set('')
        self.xl_ok = True
        self.note('xl', 'None: the base game only. You can run the setup again later to add XL.', GREY)

    def no_jp(self):
        self.jp.set('')
        self.jp_ok = True
        self.note('jp', 'None: XL\'s content keeps its English text with Japanese subtitles.', GREY)

    def note(self, which, text, colour):
        {'xbox': self.xbox_note, 'xl': self.xl_note, 'jp': self.jp_note, 'kr': self.kr_note,
         'dw4': self.dw4_note}[which].set(text)
        {'xbox': self.xbox_label, 'xl': self.xl_label, 'jp': self.jp_label,
         'kr': self.kr_label, 'dw4': self.dw4_label}[which].configure(foreground=colour)

    def check(self, path, which):
        self.note(which, 'Checking...', GREY)
        setattr(self, which + '_ok', False)
        self.update_install()

        def work():
            try:
                if which == 'xbox':
                    discs.check_xbox(path)
                    self.q.put(('check', which, True, 'Dynasty Warriors 3 (USA) - OK'))
                elif which == 'dw4':
                    n = import_dw4_music.check(path)
                    self.q.put(('check', which, True, f'Dynasty Warriors 4 (Xbox) - OK ({n} music tracks)'))
                elif which == 'kr':
                    discs.check_kr_xl(path)
                    self.q.put(('check', which, True, 'Jin Samguk Mussang 2 Maengjangjeon (Korea) - OK'))
                elif which == 'jp':
                    discs.check_jp_xl(path)
                    self.q.put(('check', which, True, 'Shin Sangoku Musou 2 Moushouden (Japan) - OK (used with the '
                                                      'XL disc)'))
                else:
                    _, has_dw3 = discs.check_ps2(path)
                    self.q.put(('check', which, True, 'Dynasty Warriors 3: Xtreme Legends (USA) - OK'
                                + (' (merged image with PS2 DW3)' if has_dw3 else '')))
            except discs.DiscError as e:
                self.q.put(('check', which, False, str(e)))
            except Exception as e:   # unreadable file and the like
                self.q.put(('check', which, False, f'Can\'t read this file: {e}'))
        threading.Thread(target=work, daemon=True).start()

    def update_install(self):
        ok = self.xbox_ok and self.xl_ok and self.jp_ok and self.kr_ok and self.dw4_ok and not self.running \
            and not self.folder_bad
        self.install.configure(state='normal' if ok else 'disabled')

    # ------------------------------------------------------------------------------------------------- setup ---
    def start(self):
        self.running = True
        self.update_install()
        self.play.configure(state='disabled')
        self.bar['value'] = 0
        xl = self.xl.get().strip() or None
        jp = self.jp.get().strip() or None
        kr = self.kr.get().strip() or None
        dw4 = self.dw4.get().strip() or None

        def work():
            try:
                setup.Setup(self.game, self.xbox.get(), xl,
                            on_say=lambda t: self.q.put(('say', t)),
                            on_step=lambda i, n, label: self.q.put(('step', i, n, label)), jp_disc=jp,
                            kr_disc=kr, dw4_disc=dw4).run()
                self.q.put(('done', True, ''))
            except discs.DiscError as e:
                self.q.put(('done', False, str(e)))
            except SystemExit as e:
                self.q.put(('done', False, str(e.code) if e.code not in (None, 0) else 'stopped'))
            except Exception as e:
                self.q.put(('done', False, f'{type(e).__name__}: {e}'))
        threading.Thread(target=work, daemon=True).start()

    def write(self, text):
        self.log.configure(state='normal')
        self.log.insert('end', text.rstrip() + '\n')
        self.log.see('end')
        self.log.configure(state='disabled')

    def poll(self):
        try:
            while True:
                m = self.q.get_nowait()
                if m[0] == 'say':
                    t = m[1]
                    if t.strip().endswith('...') or ': done' in t:
                        continue   # the step label shows these
                    self.write(t.strip())
                elif m[0] == 'step':
                    _, i, n, label = m
                    self.step.set(label if label == 'Finished' else f'Step {i + 1} of {n}: {label}')
                    self.bar['value'] = 100 * i / max(n, 1)
                elif m[0] == 'check':
                    _, which, ok, text = m
                    setattr(self, which + '_ok', ok)
                    self.note(which, text, OK if ok else BAD)
                    self.update_install()
                elif m[0] == 'done':
                    _, ok, text = m
                    self.running = False
                    self.update_install()
                    if ok:
                        self.bar['value'] = 100
                        self.step.set('Finished')
                        self.play.configure(state='normal')
                        messagebox.showinfo(TITLE, 'Setup finished.\n\nStart the game: its first start builds the '
                                                   'game code (a few minutes, a window shows it), then it plays.')
                    else:
                        self.step.set('Stopped')
                        self.write('\n' + text.strip())
                        messagebox.showerror(TITLE, text.strip()[:1500] + '\n\nFix it and press Install again: the '
                                                                          'setup continues where it stopped. '
                                                                          'Details: setup.log')
        except queue.Empty:
            pass
        self.root.after(100, self.poll)

    def start_game(self):
        subprocess.Popen([os.path.join(self.game, 'DW3.exe')], cwd=self.game)
        self.root.destroy()

    def close(self):
        if self.running and not messagebox.askyesno(TITLE, 'The setup is still running. Stop it?\n\nRunning it '
                                                           'again later continues where it stopped.'):
            return
        self.root.destroy()
        os._exit(0)   # a tool still running in the worker thread goes with the window


if __name__ == '__main__':
    Window(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', '..')).root.mainloop()
