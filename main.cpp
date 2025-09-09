// sched.cpp — Event-driven, flag-driven CPU schedulers: FCFS, SJF, SRTF, RR
// Build: g++ -std=c++17 -O2 sched.cpp -o sched

#include <bits/stdc++.h>
using namespace std;

/* ===================== Data types ===================== */

struct Proc { int pid; int arrival; int burst; };
struct Seg  { int pid; int start; int end; }; // pid == -1 => IDLE

/* ===================== Segment vector helpers ===================== */

static void seg_coalesce(vector<Seg>& v){
    if (v.size() <= 1) return;
    size_t w = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        if (w == 0) { v[w++] = v[i]; continue; }
        if (v[i].pid == v[w-1].pid && v[i].start == v[w-1].end) {
            v[w-1].end = v[i].end;
        } else {
            v[w++] = v[i];
        }
    }
    v.resize(w);
}

/* ===================== CLI config ===================== */

struct Config {
    bool run_fcfs = true, run_sjf = true, run_srtf = true, run_rr = true;
    int quantum = 2;
    bool print_gantt = true;
    bool print_pertick = false;
    bool write_csv = true;
    string csv_path = "schedule_metrics.csv";
};

static void print_help(const char *prog){
    cout << "Usage: " << prog << " [--algo=all|fcfs,sjf,srtf,rr] [--quantum=Q] [--csv=FILE|--no-csv] [--no-gantt] [--per-tick]\n";
}

static void parse_algos(Config &c, const string &val){
    c.run_fcfs = c.run_sjf = c.run_srtf = c.run_rr = false;
    if (val == "all"){ c.run_fcfs=c.run_sjf=c.run_srtf=c.run_rr=true; return; }
    string s = val;
    size_t pos = 0;
    while (pos < s.size()){
        size_t comma = s.find(',', pos);
        string tok = s.substr(pos, (comma==string::npos ? s.size() : comma) - pos);
        if (tok == "fcfs") c.run_fcfs = true;
        else if (tok == "sjf") c.run_sjf = true;
        else if (tok == "srtf") c.run_srtf = true;
        else if (tok == "rr") c.run_rr = true;
        else { cerr << "Unknown algo: " << tok << "\n"; exit(1); }
        if (comma == string::npos) break;
        pos = comma + 1;
    }
}

static void parse_args(Config &c, int argc, char **argv) {
    for (int i=1;i<argc;i++){
        string a = argv[i];
        if (a.rfind("--algo=",0)==0) parse_algos(c, a.substr(7));
        else if (a.rfind("--quantum=",0)==0) c.quantum = stoi(a.substr(10));
        else if (a == "--no-gantt") c.print_gantt = false;
        else if (a == "--per-tick") c.print_pertick = true;
        else if (a == "--no-csv") c.write_csv = false;
        else if (a.rfind("--csv=",0)==0){ c.write_csv = true; c.csv_path = a.substr(6); }
        else if (a == "--help" || a == "-h") { print_help(argv[0]); exit(0); }
        else { cerr << "Unknown option: " << a << "\n"; print_help(argv[0]); exit(1); }
    }
    if (c.quantum <= 0){ cerr << "Quantum must be > 0\n"; exit(1); }
}

/* ===================== IO helpers ===================== */

static int read_int(const char *label){
    int x;
    if (!(cin >> x)){
        cerr << "ERROR: Failed to read " << label << "\n";
        exit(1);
    }
    return x;
}

/* ===================== CSV helpers ===================== */

struct Csv {
    ofstream f;
    bool open = false;
    void open_if(const Config &cfg){
        if (!cfg.write_csv){ open = false; return; }
        f.open(cfg.csv_path);
        if (!f){ cerr << "ERROR: cannot open " << cfg.csv_path << " for writing\n"; exit(1); }
        f << "Algorithm,PID,Arrival,Burst,Start,Completion,Response,Waiting,Turnaround\n";
        open = true;
    }
    void close_if(){ if (open) f.close(); open = false; }
    void dump_algo(const string &alg, const vector<Proc> &pr, const vector<int> &start, const vector<int> &end){
        if (!open) return;
        for (size_t i=0;i<pr.size();++i){
            int resp = start[i] - pr[i].arrival;
            int tat  = end[i]   - pr[i].arrival;
            int wait = tat - pr[i].burst;
            f << alg << ',' << pr[i].pid << ',' << pr[i].arrival << ',' << pr[i].burst << ',' << start[i] << ',' << end[i] << ',' << resp << ',' << wait << ',' << tat << '\n';
        }
    }
};

/* ===================== Visuals & stats ===================== */

static void print_gantt(const string &alg, const vector<Seg> &sv, const Config &cfg){
    if (!cfg.print_gantt) return;
    cout << "Gantt — " << alg << ":\n";
    if (sv.empty()){ cout << "(empty)\n\n"; return; }
    for (size_t i=0;i<sv.size();++i){
        if (sv[i].pid == -1) cout << "[" << setw(3) << sv[i].start << "," << setw(3) << sv[i].end << ") IDLE  ";
        else cout << "[" << setw(3) << sv[i].start << "," << setw(3) << sv[i].end << ") P" << setw(4) << sv[i].pid;
        if (i+1<sv.size()) cout << "| ";
    }
    cout << "\n\n";
}

static void print_pertick(const string &alg, const vector<Seg> &sv, const Config &cfg){
    if (!cfg.print_pertick) return;
    cout << "Per-tick timeline — " << alg << ":\n";
    for (auto &s : sv){
        for (int t = s.start; t < s.end; ++t){
            if (s.pid == -1) cout << "t=" << t << ": IDLE\n";
            else cout << "t=" << t << ": P" << s.pid << '\n';
        }
    }
    cout << '\n';
}

static void print_avgs(const string &alg, const vector<Proc> &pr, const vector<int> &start, const vector<int> &end){
    double sr=0, sw=0, st=0;
    size_t n = pr.size();
    for (size_t i=0;i<n;i++){
        int resp = start[i] - pr[i].arrival;
        int tat  = end[i]   - pr[i].arrival;
        int wait = tat - pr[i].burst;
        sr += resp; sw += wait; st += tat;
    }
    cout << alg << " Averages:\n"
         << "  Response:  " << fixed << setprecision(2) << sr/n << "\n"
         << "  Waiting :  " << fixed << setprecision(2) << sw/n << "\n"
         << "  Turnaround:" << fixed << setprecision(2) << st/n << "\n\n";
}

/* ===================== Sorting helpers ===================== */

static vector<int> order_by_arrival_pid(const vector<Proc> &pr){
    int n = (int)pr.size();
    vector<int> idx(n);
    iota(idx.begin(), idx.end(), 0);
    sort(idx.begin(), idx.end(), [&](int a, int b){
        if (pr[a].arrival != pr[b].arrival) return pr[a].arrival < pr[b].arrival;
        return pr[a].pid < pr[b].pid;
    });
    return idx;
}

/* ===================== Heaps (SJF & SRTF) ===================== */

struct Heap {
    vector<int> h;
    Heap(int cap=0){ if (cap) h.reserve(cap); }
    void ensure(){ /* vector handles growth */ }
    void clear(){ h.clear(); }
    bool empty() const { return h.empty(); }
    size_t size() const { return h.size(); }
    // SJF comparator (needs Proc reference)
    void push_sjf(const vector<Proc> &pr, int idx){
        h.push_back(idx);
        int i = (int)h.size()-1;
        while (i>0){
            int p = (i-1)/2;
            int a = h[i], b = h[p];
            bool less = (pr[a].burst != pr[b].burst) ? pr[a].burst < pr[b].burst
                        : (pr[a].arrival != pr[b].arrival) ? pr[a].arrival < pr[b].arrival
                        : pr[a].pid < pr[b].pid;
            if (less){ swap(h[i], h[p]); i = p; } else break;
        }
    }
    int pop_sjf(const vector<Proc> &pr){
        int ret = h[0];
        h[0] = h.back(); h.pop_back();
        int i = 0;
        while (true){
            int l = 2*i+1, r = 2*i+2, m = i;
            if (l < (int)h.size()){
                int a = h[l], b = h[m];
                bool less = (pr[a].burst != pr[b].burst) ? pr[a].burst < pr[b].burst
                            : (pr[a].arrival != pr[b].arrival) ? pr[a].arrival < pr[b].arrival
                            : pr[a].pid < pr[b].pid;
                if (less) m = l;
            }
            if (r < (int)h.size()){
                int a = h[r], b = h[m];
                bool less = (pr[a].burst != pr[b].burst) ? pr[a].burst < pr[b].burst
                            : (pr[a].arrival != pr[b].arrival) ? pr[a].arrival < pr[b].arrival
                            : pr[a].pid < pr[b].pid;
                if (less) m = r;
            }
            if (m == i) break;
            swap(h[i], h[m]); i = m;
        }
        return ret;
    }

    // SRTF comparator uses rem[] and pr[]
    void push_srtf(const vector<Proc> &pr, const vector<int> &rem, int idx){
        h.push_back(idx);
        int i = (int)h.size()-1;
        while (i>0){
            int p = (i-1)/2;
            int a = h[i], b = h[p];
            bool less = (rem[a] != rem[b]) ? rem[a] < rem[b]
                        : (pr[a].arrival != pr[b].arrival) ? pr[a].arrival < pr[b].arrival
                        : pr[a].pid < pr[b].pid;
            if (less){ swap(h[i], h[p]); i = p; } else break;
        }
    }
    int pop_srtf(const vector<Proc> &pr, const vector<int> &rem){
        int ret = h[0];
        h[0] = h.back(); h.pop_back();
        int i = 0;
        while (true){
            int l = 2*i+1, r = 2*i+2, m = i;
            if (l < (int)h.size()){
                int a = h[l], b = h[m];
                bool less = (rem[a] != rem[b]) ? rem[a] < rem[b]
                            : (pr[a].arrival != pr[b].arrival) ? pr[a].arrival < pr[b].arrival
                            : pr[a].pid < pr[b].pid;
                if (less) m = l;
            }
            if (r < (int)h.size()){
                int a = h[r], b = h[m];
                bool less = (rem[a] != rem[b]) ? rem[a] < rem[b]
                            : (pr[a].arrival != pr[b].arrival) ? pr[a].arrival < pr[b].arrival
                            : pr[a].pid < pr[b].pid;
                if (less) m = r;
            }
            if (m == i) break;
            swap(h[i], h[m]); i = m;
        }
        return ret;
    }
};

/* ===================== Algorithms ===================== */

static void run_fcfs(const vector<Proc> &pr, Csv &csv, const Config &cfg){
    const string ALG = "FCFS";
    int n = (int)pr.size();
    vector<int> idx = order_by_arrival_pid(pr);
    vector<int> start(n, -1), end(n, -1);
    vector<Seg> sv;
    int t = 0;
    for (int k=0;k<n;k++){
        int i = idx[k];
        if (t < pr[i].arrival){ sv.push_back({-1, t, pr[i].arrival}); t = pr[i].arrival; }
        start[i] = t;
        sv.push_back({pr[i].pid, t, t + pr[i].burst});
        t += pr[i].burst;
        end[i] = t;
    }
    seg_coalesce(sv);
    cout << "\nFCFS (FIFO) Scheduling =>\n";
    print_gantt(ALG, sv, cfg);
    print_pertick(ALG, sv, cfg);
    print_avgs(ALG, pr, start, end);
    csv.dump_algo(ALG, pr, start, end);
}

static void run_sjf(const vector<Proc> &pr, Csv &csv, const Config &cfg){
    const string ALG = "SJF";
    int n = (int)pr.size();
    vector<int> start(n,-1), end(n,-1);
    vector<int> ord = order_by_arrival_pid(pr);
    Heap hp(n);
    vector<Seg> sv;
    int t = 0, k = 0, doneCnt = 0;
    if (n>0 && pr[ord[0]].arrival > t) t = pr[ord[0]].arrival;
    while (doneCnt < n){
        while (k<n && pr[ord[k]].arrival <= t){ hp.push_sjf(pr, ord[k]); ++k; }
        if (hp.empty()){
            if (k<n){
                if (t < pr[ord[k]].arrival) sv.push_back({-1, t, pr[ord[k]].arrival});
                t = pr[ord[k]].arrival;
                continue;
            } else break;
        }
        int i = hp.pop_sjf(pr);
        start[i] = t;
        sv.push_back({pr[i].pid, t, t + pr[i].burst});
        t += pr[i].burst;
        end[i] = t; ++doneCnt;
    }
    seg_coalesce(sv);
    cout << "SJF (Non-preemptive) Scheduling =>\n";
    print_gantt(ALG, sv, cfg);
    print_pertick(ALG, sv, cfg);
    print_avgs(ALG, pr, start, end);
    csv.dump_algo(ALG, pr, start, end);
}

static void run_srtf(const vector<Proc> &pr, Csv &csv, const Config &cfg){
    const string ALG = "SRTF";
    int n = (int)pr.size();
    vector<int> start(n,-1), end(n,-1), rem(n);
    for (int i=0;i<n;i++) rem[i]=pr[i].burst;
    vector<int> ord = order_by_arrival_pid(pr);
    Heap hp(n);
    vector<Seg> sv;
    int t = 0, k = 0, completed = 0;
    if (n>0 && pr[ord[0]].arrival > t) t = pr[ord[0]].arrival;
    int cur = -2; int seg_start = t;

    while (completed < n){
        while (k<n && pr[ord[k]].arrival <= t){ hp.push_srtf(pr, rem, ord[k]); ++k; }
        if (hp.empty()){
            if (k<n){
                if (cur != -1){ if (cur != -2) sv.push_back({cur, seg_start, t}); cur = -1; seg_start = t; }
                sv.push_back({-1, t, pr[ord[k]].arrival});
                t = pr[ord[k]].arrival;
                cur = -2; seg_start = t;
                continue;
            } else break;
        }
        int i = hp.h[0]; // peek
        if (start[i] == -1) start[i] = t;
        int next_arrival = (k<n) ? pr[ord[k]].arrival : INT_MAX;
        int finish_time = t + rem[i];
        if (finish_time <= next_arrival){
            if (cur != pr[i].pid){ if (cur != -2) sv.push_back({cur, seg_start, t}); cur = pr[i].pid; seg_start = t; }
            t = finish_time; rem[i] = 0;
            hp.pop_srtf(pr, rem);
            end[i] = t; ++completed;
        } else {
            int run_len = next_arrival - t;
            if (cur != pr[i].pid){ if (cur != -2) sv.push_back({cur, seg_start, t}); cur = pr[i].pid; seg_start = t; }
            t += run_len; rem[i] -= run_len;
            hp.pop_srtf(pr, rem);
            hp.push_srtf(pr, rem, i);
        }
    }
    if (cur != -2) sv.push_back({cur, seg_start, t});
    seg_coalesce(sv);
    cout << "SRTF (Preemptive SJF) Scheduling =>\n";
    print_gantt(ALG, sv, cfg);
    print_pertick(ALG, sv, cfg);
    print_avgs(ALG, pr, start, end);
    csv.dump_algo(ALG, pr, start, end);
}

static void run_rr(const vector<Proc> &pr, int quantum, Csv &csv, const Config &cfg){
    char buf[128]; snprintf(buf, sizeof(buf), "RoundRobin(q=%d)", quantum);
    string ALG(buf);
    int n = (int)pr.size();
    vector<int> start(n,-1), end(n,-1), rem(n);
    vector<int> inq(n,0);
    for (int i=0;i<n;i++) rem[i]=pr[i].burst;
    vector<int> ord = order_by_arrival_pid(pr);
    deque<int> q;
    vector<Seg> sv;
    int t = 0, k = 0, completed = 0;
    if (n>0 && pr[ord[0]].arrival > t) t = pr[ord[0]].arrival;
    while (k<n && pr[ord[k]].arrival <= t){ q.push_back(ord[k]); inq[ord[k]] = 1; ++k; }

    int cur_pid = -2; int seg_start = t;
    while (completed < n){
        if (q.empty()){
            if (k<n){
                if (cur_pid != -1){ if (cur_pid != -2) sv.push_back({cur_pid, seg_start, t}); cur_pid = -1; seg_start = t; }
                sv.push_back({-1, t, pr[ord[k]].arrival});
                t = pr[ord[k]].arrival;
                cur_pid = -2; seg_start = t;
                while (k<n && pr[ord[k]].arrival <= t){ if (!inq[ord[k]]){ q.push_back(ord[k]); inq[ord[k]] = 1; } ++k; }
                continue;
            } else break;
        }
        int i = q.front(); q.pop_front(); inq[i] = 0;
        if (start[i] == -1) start[i] = t;
        if (cur_pid != pr[i].pid){
            if (cur_pid != -2) sv.push_back({cur_pid, seg_start, t});
            cur_pid = pr[i].pid; seg_start = t;
        }
        int slice = min(rem[i], quantum);
        t += slice; rem[i] -= slice;
        while (k<n && pr[ord[k]].arrival <= t){ if (!inq[ord[k]]){ q.push_back(ord[k]); inq[ord[k]] = 1; } ++k; }
        if (rem[i] == 0){ end[i] = t; ++completed; }
        else { q.push_back(i); inq[i] = 1; }
    }
    if (cur_pid != -2) sv.push_back({cur_pid, seg_start, t});
    seg_coalesce(sv);
    cout << "Round Robin Scheduling (q=" << quantum << ") =>\n";
    print_gantt(ALG, sv, cfg);
    print_pertick(ALG, sv, cfg);
    print_avgs(ALG, pr, start, end);
    csv.dump_algo(ALG, pr, start, end);
}

/* ===================== Main ===================== */

int main(int argc, char **argv){
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    Config cfg;
    parse_args(cfg, argc, argv);

    cout << "Number of Processes: ";
    int n = read_int("number of processes");
    if (n <= 0){ cerr << "ERROR: n must be positive\n"; return 1; }

    vector<Proc> pr;
    pr.reserve(n);
    cout << "Enter details for each process on its own line: PID Arrival Burst\n";
    for (int i=0;i<n;i++){
        int pid = read_int("PID");
        int arr = read_int("Arrival");
        int bur = read_int("Burst");
        if (arr < 0 || bur <= 0){ cerr << "ERROR: Arrival >= 0, Burst > 0\n"; return 1; }
        pr.push_back({pid, arr, bur});
    }

    Csv csv; csv.open_if(cfg);

    if (cfg.run_fcfs) run_fcfs(pr, csv, cfg);
    if (cfg.run_sjf)  run_sjf (pr, csv, cfg);
    if (cfg.run_srtf) run_srtf(pr, csv, cfg);
    if (cfg.run_rr)   run_rr  (pr, cfg.quantum, csv, cfg);

    if (csv.open){ csv.close_if(); cout << "CSV written: " << cfg.csv_path << "\n"; }
    return 0;
}
