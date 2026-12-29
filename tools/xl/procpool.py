"""Work on several processor cores that also gets through on a PC short of memory: what the setup's tools use in place of
multiprocessing.Pool.

Pool starts one worker per processor thread whatever memory is free, and numpy's OpenBLAS reserves some 32 MB per
processor thread in every process that loads it: 0.5 GB a worker and 10 GB in all with 16 threads, though each worker
uses about 30 MB. Windows then refuses a new process (WinError 1455, "The paging file is too small", a player's report,
2026-12-25), and a worker that dies while it starts is replaced for ever, so the setup can also hang.

    for i, result in procpool.each(fn, jobs, mb): ...     results as they come, i = the job's place in jobs
    results = procpool.run(fn, jobs, mb)                  all of them, in the jobs' order

mb: the memory one worker needs at most with the largest job. As many workers as the processor has threads, the free
memory holds and most allows; one that can't start or dies, or runs out of memory, is not replaced and its job goes to
another, down to this process doing the work itself. A job with another error, or whose worker crashed, is tried again in
a new worker; the fifth time its error is raised here, as Pool does (the same player's PC gave errors correct code can't
give, "'int' object is not an iterator" in a loop over a range, each time at another place)."""
import ctypes
import multiprocessing
import os
import traceback
from multiprocessing.connection import wait

# one BLAS thread a process (the tools don't gain from more): read when numpy loads, so by the workers, not by a caller
# that has loaded numpy already (setup.py sets it for the tools themselves)
os.environ['OPENBLAS_NUM_THREADS'] = '1'

SPARE_MB = 512     # left free for Windows and the other programs
MOST = 30          # (Windows waits for 63 things at most, two a worker)
TRIES = 5          # of one job, for errors that are not about memory
CRASHES = (0xC0000005, 0xC000001D, 0xC0000094, 0xC0000096, 0xC00000FD, 0xC0000374, 0xC0000409, 0x80000003)   # exit codes
NO_MEMORY = (8, 14, 1450, 1455)   # Windows' errors: not enough memory / storage / resources, the paging file is too small


def free_mb():
    """the memory Windows can still give out, in MB: the smaller of free RAM and what is left of RAM + paging file"""
    m = (ctypes.c_ulonglong * 8)(64)   # MEMORYSTATUSEX: its size (and the load), RAM, free RAM, RAM + paging file, free of it
    if not ctypes.windll.kernel32.GlobalMemoryStatusEx(m):
        return 0
    return min(m[2], m[4]) >> 20


def out_of_memory(e):
    return isinstance(e, MemoryError) or isinstance(e, OSError) and getattr(e, 'winerror', None) in NO_MEMORY


def count(jobs, mb, most=None):
    cores = getattr(os, 'process_cpu_count', os.cpu_count)() or 1
    return max(1, min(jobs, cores, most or MOST, MOST, (free_mb() - SPARE_MB) // mb))


def _work(conn, fn):
    """a worker: says it is there, then takes (place, job) and sends (place, result, error) until the other end closes"""
    try:
        conn.send((None, None, None))
        while True:
            i, job = conn.recv()
            try:
                answer = (i, fn(job), None)
            except Exception as e:
                e.add_note(traceback.format_exc())   # where in the worker it was
                answer = (i, None, e)
            conn.send(answer)
    except (EOFError, OSError):
        pass


def _start(fn):
    """(worker, its connection), or None if Windows can't start one more"""
    here = there = None
    try:
        here, there = multiprocessing.Pipe()
        p = multiprocessing.Process(target=_work, args=(there, fn), daemon=True)
        p.start()
        return p, here
    except (OSError, MemoryError):
        if here:
            here.close()
        return None
    finally:
        if there:
            there.close()   # the worker has its own: when it ends, reading here ends too


def each(fn, jobs, mb, most=None):
    jobs = list(jobs)
    todo = list(range(len(jobs)))[::-1]   # taken from the end: in the jobs' order
    n = count(len(jobs), mb, most)
    busy = {}   # connection -> (worker, the place of its job; None while it starts)
    started = []
    failed = {}   # the place of a job -> how often it failed

    def again(i, error):
        """job i goes back on the list, or its error is raised if that was its last try"""
        failed[i] = failed.get(i, 0) + 1
        if failed[i] >= TRIES:
            raise error
        print(f'  (job {i + 1} of {len(jobs)} failed and is tried again: {type(error).__name__}: {error})', flush=True)
        todo.append(i)

    def fewer():
        print(f'  (short of memory: {len(busy) or "one"} at a time from here)', flush=True)

    def answer(conn, p):
        """what a worker sent; if it died, a RuntimeError for a crash in a job, else a MemoryError"""
        try:
            if conn.poll():
                return conn.recv()
            if p.is_alive():
                return None
        except (EOFError, OSError, MemoryError):
            pass
        p.join(10)
        if busy[conn][1] is not None and (p.exitcode or 0) & 0xFFFFFFFF in CRASHES:
            return None, None, RuntimeError(f'a worker crashed ({p.exitcode & 0xFFFFFFFF:#x})')
        return None, None, MemoryError('a worker ended early')

    try:
        for _ in range(n if n > 1 else 0):
            w = _start(fn)
            if not w:
                fewer()
                break
            started.append(w[0])
            busy[w[1]] = (w[0], None)
        while busy and (todo or any(i is not None for _, i in busy.values())):
            # the workers themselves too: one that dies while it loads its modules leaves its end of the connection open
            # (multiprocessing keeps a copy here until the worker takes it), so reading would wait for ever
            wait(list(busy) + [p.sentinel for p, _ in busy.values()])
            for conn, (p, i) in list(busy.items()):
                got = answer(conn, p)
                if got is None:
                    continue
                _, result, error = got
                del busy[conn]
                if error is not None and not out_of_memory(error):
                    conn.close()   # this worker ends, a new one takes its place
                    again(i, error)
                    w = _start(fn)
                    if w:
                        started.append(w[0])
                        busy[w[1]] = (w[0], None)
                    continue
                if error is not None:
                    if i is not None:
                        todo.append(i)
                    conn.close()
                    fewer()
                    continue
                if todo:   # only to a worker that has just answered: a big job is not sent to one that never reads it
                    k = todo.pop()
                    try:
                        conn.send((k, jobs[k]))
                        busy[conn] = (p, k)
                    except (OSError, MemoryError):
                        todo.append(k)
                        conn.close()
                        fewer()
                else:
                    conn.close()   # it ends
                if i is not None:
                    yield i, result
    finally:
        for conn, (p, _) in busy.items():
            p.terminate()
            conn.close()
        for p in started:   # their memory is free again before what comes next
            p.join(10)
    while todo:   # one at a time, here
        i = todo.pop()
        try:
            r = fn(jobs[i])
        except Exception as e:
            if out_of_memory(e):
                raise
            again(i, e)
            continue
        yield i, r


def run(fn, jobs, mb, most=None):
    jobs = list(jobs)
    out = [None] * len(jobs)
    for i, r in each(fn, jobs, mb, most):
        out[i] = r
    return out
