#!/usr/bin/env python3
# Minimal SSR GUI (6 channels) - requires: pip install pyserial
import tkinter as tk
from tkinter import ttk, messagebox
import serial, serial.tools.list_ports, time

BAUD = 115200
NUM_CH = 6

class App:
    def __init__(self, root):
        self.root = root; root.title("SSR GUI")
        self.ser = None; self.buf = b""; self.states = [False]*NUM_CH

        top = ttk.Frame(root); top.pack(padx=8, pady=8, fill="x")
        self.port_cmb = ttk.Combobox(top, width=24, state="readonly")
        self._refresh_ports(); self.port_cmb.grid(row=0, column=0, padx=4)
        ttk.Button(top, text="Refresh", command=self._refresh_ports).grid(row=0, column=1, padx=4)
        ttk.Button(top, text="Connect", command=self._connect).grid(row=0, column=2, padx=4)
        ttk.Button(top, text="Disconnect", command=self._disconnect).grid(row=0, column=3, padx=4)
        ttk.Button(top, text="ALL OFF", command=lambda: self._send("ALL_OFF")).grid(row=0, column=4, padx=8)

        # Channel tiles
        grid = ttk.Frame(root); grid.pack(padx=8, pady=8)
        self.leds = []
        for i in range(NUM_CH):
            f = ttk.Frame(grid, padding=6, relief="groove"); f.grid(row=i//3, column=i%3, padx=6, pady=6)
            ttk.Label(f, text=f"Ch {i+1}", font=("Consolas", 12, "bold")).pack()
            c = tk.Canvas(f, width=22, height=22, highlightthickness=0)
            dot = c.create_oval(4,4,18,18, fill="red", outline="black"); c.pack(pady=4)
            self.leds.append((c,dot))
            ttk.Button(f, text="ON",  width=6, command=lambda ch=i: self._send(f"ON:{ch}")).pack(side="left", padx=3)
            ttk.Button(f, text="OFF", width=6, command=lambda ch=i: self._send(f"OFF:{ch}")).pack(side="left", padx=3)

        # --- Sequences BELOW the channel tiles (buttons, not a dropdown) ---
        seq = ttk.LabelFrame(root, text="Sequences")
        seq.pack(padx=8, pady=(0,8), fill="x")
        ttk.Button(seq, text="Sequence 1: CH3 ON + CH2 ON",
                   command=lambda: self._apply_state(1)).pack(anchor="w", padx=6, pady=4)
        ttk.Button(seq, text="Sequence 2: CH3 OFF + CH2 ON",
                   command=lambda: self._apply_state(2)).pack(anchor="w", padx=6, pady=4)
        ttk.Button(seq, text="Sequence 3: CH2 OFF + CH4 ON",
                   command=lambda: self._apply_state(3)).pack(anchor="w", padx=6, pady=4)

        root.after(50, self._poll)

    def _refresh_ports(self):
        ports = [p.device for p in serial.tools.list_ports.comports()]
        self.port_cmb["values"] = ports
        if ports: self.port_cmb.current(0)

    def _connect(self):
        if self.ser:
            messagebox.showinfo("Connected", f"Already connected to {self.ser.port}.")
            return
        port = self.port_cmb.get()
        if not port:
            messagebox.showerror("Error", "Choose a port")
            return
        try:
            self.ser = serial.Serial(port, BAUD, timeout=0)
            self.ser.reset_input_buffer()
            self.ser.reset_output_buffer()
            time.sleep(2.0)
            messagebox.showinfo("Connected", f"Connected to {port} at {BAUD} baud.")
            self._send("PING"); self._send("STATUS")
        except Exception as e:
            self.ser = None
            messagebox.showerror("Error", f"Connect failed: {e}")

    def _disconnect(self):
        if not self.ser:
            messagebox.showinfo("Disconnected", "Already disconnected.")
            return
        try:
            self._send("ALL_OFF")
        except:
            pass
        try:
            self.ser.close()
        except:
            pass
        finally:
            self.ser = None
        for i in range(NUM_CH):
            self._set_led(i, False)
        messagebox.showinfo("Disconnected", "Disconnected successfully.")

    def _apply_state(self, sid: int):
        # Starts immediately; Arduino enforces sequencing + deadtime internally
        self._send(f"STATE:{sid}")
        # Ask for a fresh status shortly after to update LEDs
        self.root.after(100, lambda: self._send("STATUS"))

    def _send(self, s):
        if self.ser: self.ser.write((s+"\n").encode("utf-8"))

    def _set_led(self, ch, on):
        c,dot = self.leds[ch]; c.itemconfig(dot, fill=("green" if on else "red")); self.states[ch]=on

    def _poll(self):
        try:
            if self.ser:
                while self.ser.in_waiting:
                    self.buf += self.ser.read(self.ser.in_waiting)
                    while b"\n" in self.buf:
                        line, self.buf = self.buf.split(b"\n", 1)
                        self._handle(line.decode(errors="ignore").strip())
        except:
            pass
        self.root.after(50, self._poll)

    def _handle(self, s):
        if s.startswith(("CHANNEL:", "STATUS:")):
            parts = s.split(":")
            if len(parts)>=3:
                try:
                    ch = int(parts[1]); state = (parts[2]=="ON")
                    if 0<=ch<NUM_CH: self._set_led(ch, state)
                except:
                    pass

if __name__ == "__main__":
    root = tk.Tk(); App(root); root.mainloop()
