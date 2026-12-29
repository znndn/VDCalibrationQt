function vd_wire(direction,data)
global rawRx wireStart
if strcmp(direction,'rx'), rawRx=data(:)'; end
f=fopen(fullfile(getenv('VD_OUT'),'wire.tsv'),'a');
assert(f>0)
c=onCleanup(@() fclose(f));
fprintf(f,'%.9f\t%s\t',java.lang.System.nanoTime()/1e9-wireStart,direction);
fprintf(f,'%02x',data);
fprintf(f,'\n');
end
