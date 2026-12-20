import argparse, concurrent.futures, json, pathlib, subprocess, time

def run(exe, source, output, timeout):
    start=time.monotonic(); target=output/(source.stem+'.vcd')
    try:
        p=subprocess.run([exe,'simulate',str(source),str(target)],capture_output=True,text=True,timeout=timeout)
        return dict(source=str(source),status=p.returncode,stdout=p.stdout,stderr=p.stderr,seconds=time.monotonic()-start)
    except subprocess.TimeoutExpired:
        return dict(source=str(source),status='timeout',seconds=time.monotonic()-start)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('exe');p.add_argument('sources',nargs='+');p.add_argument('--jobs',type=int,default=4);p.add_argument('--timeout',type=int,default=60);p.add_argument('--output',default='results');a=p.parse_args()
    out=pathlib.Path(a.output);out.mkdir(parents=True,exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        results=list(pool.map(lambda s:run(a.exe,pathlib.Path(s),out,a.timeout),a.sources))
    (out/'results.json').write_text(json.dumps(results,indent=2));raise SystemExit(any(r['status']!=0 for r in results))