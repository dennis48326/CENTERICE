import multiprocessing as m,time,sys
def f(t):
    e=time.time()+t
    while time.time()<e: sum(range(9999))
if __name__=='__main__':
    p=[m.Process(target=f,args=(float(sys.argv[1]),)) for _ in range(m.cpu_count())]; [x.start() for x in p]; [x.join() for x in p]
