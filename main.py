# sched.py — CPU Scheduling Simulator in Python
# Usage: python sched.py

import csv
from collections import deque


class Process:
    def __init__(self, pid, arrival, burst):
        self.pid = pid
        self.arrival = arrival
        self.burst = burst


class Segment:
    def __init__(self, pid, start, end):
        self.pid = pid  # -1 => IDLE
        self.start = start
        self.end = end


class Scheduler:
    def __init__(self, processes):
        self.processes = sorted(processes, key=lambda p: (p.arrival, p.pid))

    def avg_metrics(self, start, end):
        n = len(self.processes)
        total_resp, total_wait, total_tat = 0, 0, 0
        for i, p in enumerate(self.processes):
            resp = start[i] - p.arrival
            tat = end[i] - p.arrival
            wait = tat - p.burst
            total_resp += resp
            total_wait += wait
            total_tat += tat
        return total_resp / n, total_wait / n, total_tat / n

    def print_gantt(self, name, segments):
        print(f"\nGantt — {name}:")
        if not segments:
            print("(empty)\n")
            return
        line = []
        for seg in segments:
            if seg.pid == -1:
                line.append(f"[{seg.start:3},{seg.end:3}) IDLE")
            else:
                line.append(f"[{seg.start:3},{seg.end:3}) P{seg.pid}")
        print(" | ".join(line), "\n")

    def export_csv(self, name, segments, start, end, avg):
        """Export results to CSV"""
        filename = f"{name.lower().replace(' ', '_')}.csv"
        with open(filename, "w", newline="") as f:
            writer = csv.writer(f)
            writer.writerow(["Algorithm", name])
            writer.writerow([])

            # Segments (Gantt chart)
            writer.writerow(["Start", "End", "PID"])
            for seg in segments:
                writer.writerow([seg.start, seg.end, "IDLE" if seg.pid == -1 else f"P{seg.pid}"])
            writer.writerow([])

            # Per-process metrics
            writer.writerow(["PID", "Arrival", "Burst", "Start", "End",
                             "Response", "Waiting", "Turnaround"])
            for i, p in enumerate(self.processes):
                resp = start[i] - p.arrival
                tat = end[i] - p.arrival
                wait = tat - p.burst
                writer.writerow([p.pid, p.arrival, p.burst,
                                 start[i], end[i], resp, wait, tat])
            writer.writerow([])

            # Averages
            writer.writerow(["Average Response", "Average Waiting", "Average Turnaround"])
            writer.writerow([f"{avg[0]:.2f}", f"{avg[1]:.2f}", f"{avg[2]:.2f}"])

        print(f"CSV exported: {filename}")


class FCFSScheduler(Scheduler):
    def run(self):
        t = 0
        start, end, segs = {}, {}, []
        for p in self.processes:
            if t < p.arrival:
                segs.append(Segment(-1, t, p.arrival))
                t = p.arrival
            start[p.pid] = t
            segs.append(Segment(p.pid, t, t + p.burst))
            t += p.burst
            end[p.pid] = t
        self.print_gantt("FCFS", segs)
        r, w, tat = self.avg_metrics([start[p.pid] for p in self.processes],
                                     [end[p.pid] for p in self.processes])
        print(f"FCFS Averages:\n  Response: {r:.2f}\n  Waiting: {w:.2f}\n  Turnaround: {tat:.2f}\n")
        self.export_csv("FCFS", segs,
                        [start[p.pid] for p in self.processes],
                        [end[p.pid] for p in self.processes],
                        (r, w, tat))
        return segs


class SJFScheduler(Scheduler):
    def run(self):
        t, k, n = 0, 0, len(self.processes)
        start, end, segs = {}, {}, []
        ready = []

        while k < n or ready:
            while k < n and self.processes[k].arrival <= t:
                ready.append(self.processes[k])
                k += 1
            if not ready:
                t = self.processes[k].arrival
                continue
            ready.sort(key=lambda p: (p.burst, p.arrival, p.pid))
            p = ready.pop(0)
            start[p.pid] = t
            segs.append(Segment(p.pid, t, t + p.burst))
            t += p.burst
            end[p.pid] = t

        self.print_gantt("SJF", segs)
        r, w, tat = self.avg_metrics([start[p.pid] for p in self.processes],
                                     [end[p.pid] for p in self.processes])
        print(f"SJF Averages:\n  Response: {r:.2f}\n  Waiting: {w:.2f}\n  Turnaround: {tat:.2f}\n")
        self.export_csv("SJF", segs,
                        [start[p.pid] for p in self.processes],
                        [end[p.pid] for p in self.processes],
                        (r, w, tat))
        return segs


class SRTFScheduler(Scheduler):
    def run(self):
        n = len(self.processes)
        rem = {p.pid: p.burst for p in self.processes}
        start, end, segs = {}, {}, []
        t, k, completed = 0, 0, 0
        ready = []

        cur_pid = None
        seg_start = t

        while completed < n:
            while k < n and self.processes[k].arrival <= t:
                ready.append(self.processes[k])
                k += 1
            if not ready:
                t = self.processes[k].arrival
                continue
            ready.sort(key=lambda p: (rem[p.pid], p.arrival, p.pid))
            p = ready[0]
            if p.pid != cur_pid:
                if cur_pid is not None:
                    segs.append(Segment(cur_pid, seg_start, t))
                cur_pid, seg_start = p.pid, t
            if p.pid not in start:
                start[p.pid] = t
            rem[p.pid] -= 1
            t += 1
            if rem[p.pid] == 0:
                ready.pop(0)
                end[p.pid] = t
                completed += 1
        segs.append(Segment(cur_pid, seg_start, t))

        self.print_gantt("SRTF", segs)
        r, w, tat = self.avg_metrics([start[p.pid] for p in self.processes],
                                     [end[p.pid] for p in self.processes])
        print(f"SRTF Averages:\n  Response: {r:.2f}\n  Waiting: {w:.2f}\n  Turnaround: {tat:.2f}\n")
        self.export_csv("SRTF", segs,
                        [start[p.pid] for p in self.processes],
                        [end[p.pid] for p in self.processes],
                        (r, w, tat))
        return segs


class RRScheduler(Scheduler):
    def __init__(self, processes, quantum):
        super().__init__(processes)
        self.quantum = quantum

    def run(self):
        n = len(self.processes)
        rem = {p.pid: p.burst for p in self.processes}
        start, end, segs = {}, {}, []
        q = deque()
        t, k, completed = 0, 0, 0

        while k < n and self.processes[k].arrival <= t:
            q.append(self.processes[k])
            k += 1

        cur_pid, seg_start = None, t

        while completed < n:
            if not q:
                t = self.processes[k].arrival
                q.append(self.processes[k])
                k += 1
                continue
            p = q.popleft()
            if p.pid != cur_pid:
                if cur_pid is not None:
                    segs.append(Segment(cur_pid, seg_start, t))
                cur_pid, seg_start = p.pid, t
            if p.pid not in start:
                start[p.pid] = t
            slice_ = min(rem[p.pid], self.quantum)
            t += slice_
            rem[p.pid] -= slice_
            while k < n and self.processes[k].arrival <= t:
                q.append(self.processes[k])
                k += 1
            if rem[p.pid] > 0:
                q.append(p)
            else:
                end[p.pid] = t
                completed += 1
        segs.append(Segment(cur_pid, seg_start, t))

        self.print_gantt(f"RR (q={self.quantum})", segs)
        r, w, tat = self.avg_metrics([start[p.pid] for p in self.processes],
                                     [end[p.pid] for p in self.processes])
        print(f"RR(q={self.quantum}) Averages:\n  Response: {r:.2f}\n  Waiting: {w:.2f}\n  Turnaround: {tat:.2f}\n")
        self.export_csv(f"RR_q{self.quantum}", segs,
                        [start[p.pid] for p in self.processes],
                        [end[p.pid] for p in self.processes],
                        (r, w, tat))
        return segs


if __name__ == "__main__":
    n = int(input("Number of processes: "))
    processes = []
    print("Enter: PID Arrival Burst")
    for _ in range(n):
        pid, arr, bur = map(int, input().split())
        processes.append(Process(pid, arr, bur))

    # Run all algorithms
    FCFSScheduler(processes).run()
    SJFScheduler(processes).run()
    SRTFScheduler(processes).run()
    RRScheduler(processes, quantum=2).run()
