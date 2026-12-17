#!/bin/bash
# Usage: bash energy.sh OUTPUT_DIR. No password prompt, no system changes.
set -eu
umask 077
export LC_ALL=C
export XE_ENERGY_DIR="$(cd "$(dirname "$0")" && pwd)"
exec /usr/bin/perl - "$@" <<'PERL'
use strict;
use warnings;
use JSON::PP;
use POSIX qw(WNOHANG);
use Time::HiRes qw(time sleep clock_gettime CLOCK_MONOTONIC);
use Time::Local qw(timegm);
use File::Temp qw(tempdir tempfile);

use Cwd qw(abs_path);
use List::Util qw(sum min max);

sub now { clock_gettime(CLOCK_MONOTONIC) }
sub save {
    my ($path,$object)=@_;
    open my $f,'>',"$path.tmp" or die "write failed\n";
    print $f JSON::PP->new->canonical->pretty->encode($object);
    close $f and rename "$path.tmp",$path or die "save failed\n";
}
# Only these fields leave the parser. Intel headers contain private boot arguments.
sub samples {
    my ($in,$csv)=@_;
    my @rows;
    my %month;
    @month{qw(Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec)}=(0..11);
    my $r;
    my $flush=sub {
        return unless $r;
        die "incomplete sample\n" if grep { !defined $_ } @$r;
        die "invalid interval\n" unless $r->[1]>=0.7 && $r->[1]<=1.5;
        die "invalid telemetry\n" if $r->[2]<=0 || $r->[3]>101 || $r->[4]>101; # Intel reports small overshoots, keep raw values
        push @rows,$r;
        print $csv join(',',@$r),"\n" if $csv;
    };
    while (<$in>) {
        if (/^\*\*\* Sampled system activity/) {
            $flush->();
            /\(\w+ (\w+) +(\d+) (\d+):(\d+):(\d+) (\d+) ([+-])(\d\d)(\d\d)\) \(([\d.]+)ms elapsed\)/
                or die "unsupported timestamp\n";
            my ($mon,$d,$h,$m,$s,$y,$sign,$zh,$zm,$ms)=($1,$2,$3,$4,$5,$6,$7,$8,$9,$10);
            die "month\n" unless exists $month{$mon};
            my $end=timegm($s,$m,$h,$d,$month{$mon},$y)-($sign eq '+' ? 1:-1)*($zh*3600+$zm*60);
            $r=[$end,$ms/1000,undef,undef,undef];
        }
        next unless $r;
        $r->[2]=0+$1 if /^Intel energy model derived package power \(CPUs\+GT\+SA\):\s+(\d+(?:\.\d+)?)W\s*$/;
        $r->[3]=0+$1 if /^Cores Active:\s+(\d+(?:\.\d+)?)%/;
        $r->[4]=0+$1 if /^GPU Active:\s+(\d+(?:\.\d+)?)%/;
    }
    $flush->();
    return \@rows;
}
# Integer-second timestamps bound the origin of the contiguous intervals.
# Estimate partial boundary intervals at constant average power.
sub window {
    my ($rows,$a,$b)=@_;
    my ($t,$lo,$hi)=(0,0,1e12);
    for (@$rows) {
        $t+=$_->[1];
        $lo=max($lo,$_->[0]-$t);
        $hi=min($hi,$_->[0]+1-$t);
    }
    die "clock gap\n" if $lo>$hi+0.05;
    die "outside meter\n" unless $a>=$hi && $b<=$lo+$t && $b>$a;
    my $left=($lo+$hi)/2;
    my @v=(0,0,0);
    for my $r (@$rows) {
        my $right=$left+$r->[1];
        my $length=max(0,min($b,$right)-max($a,$left));
        $v[$_]+=$length*$r->[$_+2] for 0..2;
        $left=$right;
    }
    return {seconds=>$b-$a,joules=>$v[0],watts=>$v[0]/($b-$a),
        cores_pct=>$v[1]/($b-$a),gpu_pct=>$v[2]/($b-$a)};
}
if (@ARGV==1 && $ARGV[0] eq '--replay') {
    # The embedded program occupies stdin. Use file descriptor 3 for a saved Intel trace.
    open my $input,'<&=3' or die "missing trace on fd 3\n";
    my $rows=samples($input);
    die "short trace\n" if @$rows<6;
    print encode_json({samples=>scalar @$rows,interior=>window($rows,$rows->[0][0]+1,$rows->[-1][0]-1),
        weighted_w=>sum(map {$_->[1]*$_->[2]} @$rows)/sum(map {$_->[1]} @$rows)}),"\n";
    exit;
}
die "usage: bash energy.sh OUTPUT_DIR as desktop user\n" unless @ARGV==1 && $>!=0;
mkdir $ARGV[0] or die "output directory\n" unless -d $ARGV[0];
my $out=tempdir('energy-XXXXXXXX',DIR=>abs_path($ARGV[0]),CLEANUP=>0);
print "$out\n";
chdir $ENV{XE_ENERGY_DIR} or die "kit directory\n";
my $player='./XePlayer.app/Contents/MacOS/XePlayer';
my $gpu=`./metal_probe --select-device`;
chomp $gpu;
die "device unavailable\n" if $? || $gpu!~/^(?:0x)?[\da-fA-F]+$/;
my ($meter,$child,$source,$last);
my @results;
my %stats;
my @fields=qw(round case status source seconds watts cores_pct gpu_pct joules confirmed submitted cpu_s cpu_ms_frame joules_frame frames_joule pre_w post_w);
open my $csv,'>',"$out/series.csv" or die;
$csv->autoflush(1);
print $csv join(',',@fields),"\n";
open my $power,'>',"$out/source.csv" or die;
$power->autoflush(1);
print $power "epoch,source,cpu_speed_limit\n";
sub check_source {
    my $at=now();
    die "monitor_gap\n" if defined $last && $at-$last>2.5;
    $last=$at;
    my $raw=`/usr/bin/pmset -g batt`;
    die "source_unknown\n" if $? || $raw!~/Now drawing from '(AC|Battery) Power'/;
    my $current=$1;
    my $thermal=`/usr/bin/pmset -g therm 2>/dev/null`;
    my $limit=$thermal=~/CPU_Speed_Limit\s*=\s*(\d+)/ ? $1 : '';
    print $power join(',',time(),$current,$limit),"\n";
    $source //= $current;
    die "source_changed\n" unless $source eq $current;
    die "thermal_limit\n" if $limit ne '' && $limit<100;
}
sub supervise {
    my ($duration,$wait)=@_;
    # Let child completion wake sleep instead of spinning on waitpid.
    local $SIG{CHLD}=sub {};
    my $end=now()+$duration;
    while (1) {
        check_source() if now()-$last>=0.95;
        if ($meter && waitpid($meter,WNOHANG)) {
            my $rc=$?;
            undef $meter;
            die "meter_failed\n" if $rc;
            return if $wait eq 'meter';
            die "meter_short\n";
        }
        if ($child && waitpid($child,WNOHANG)) {
            my $rc=$?;
            undef $child;
            die "player_failed\n" if $rc;
            return;
        }
        last if now()>=$end;
        sleep min(0.20,max(0,$end-now()));
    }
    die "timeout\n" if $wait;
}
sub launch {
    my ($case)=@_;
    my ($codec,$q)=split /-q/,$case;
    my @args=('--gpu',$gpu,'--smoke',$q?13:5);
    if ($q) { push @args,'--integrated','--depth',$q,abs_path("clips/$codec-8-720-30.webm") }
    else { push @args,abs_path("clips/$codec-1080-60.mp4") }
    die "fixture_missing\n" unless defined $args[-1] && -f $args[-1];
    my ($log,$err)=(File::Temp->new(),File::Temp->new());
    unlink "$log","$err" or die "tempfile\n";
    my $a=time();
    $child=fork();
    die "fork\n" unless defined $child;
    if (!$child) {
        $SIG{INT}=$SIG{TERM}=$SIG{ALRM}='DEFAULT';
        POSIX::setpgid(0,0);
        open STDOUT,'>&',$log or exit 125;
        open STDERR,'>&',$err or exit 125;
        exec '/usr/bin/time','-l',$player,@args or exit 127;
    }
    supervise(15,'player');
    my $b=time();
    seek $log,0,0;
    seek $err,0,0;
    my ($line,$cpu);
    while (<$log>) { $line=$_ if /^\{/ }
    while (<$err>) { $cpu=$1+$2 if /real\s+([\d.]+) user\s+([\d.]+) sys/ }
    die "cpu_missing\n" unless defined $cpu;
    my $r=eval { decode_json($line) };
    die "bad_playback\n" unless $r && $r->{smokePassed} && !$r->{failed} &&
        defined $r->{presentationDrain}{timeout} && !$r->{presentationSamplesTruncated} &&
        $r->{submitted}==$r->{completedCallbacks} && !$r->{presentationDrain}{timeout} &&
        $r->{distinctFreshPTS}>0 && $r->{distinctFreshPTS}<=$r->{submitted};
    die "incomplete_input\n" if $q && !($r->{stream}{cleanEnd} &&
        $r->{stream}{framesRead}==300 && $r->{stream}{depth}==$q && !$r->{stream}{pending});
    return ($a,$b,$cpu,$r->{distinctFreshPTS},$r->{submitted});
}
sub measure {
    my ($row)=@_;
    check_source();
    my $path="$out/$row->{round}-$row->{case}.csv";
    open my $sink,'>',$path or die "meter_csv\n";
    print $sink "end_epoch,seconds,package_w,cores_pct,gpu_pct\n";
    $sink->autoflush(1);
    my $clock=time()-now();
    $meter=fork();
    die "fork\n" unless defined $meter;
    if (!$meter) {
        $SIG{INT}=$SIG{TERM}=$SIG{ALRM}='DEFAULT';
        open my $pipe,'-|','/usr/bin/sudo','-n','/usr/bin/powermetrics','-i','1000','-n','37',
            '--samplers','cpu_power' or exit 1;
        my $rows=eval { samples($pipe,$sink) };
        exit 1 unless $rows;
        close $pipe or exit 1;
        exit(@$rows==37 ? 0:1);
    }
    close $sink;
    supervise(6,'');
    my $warm=time();
    launch($row->{case});
    my ($a,$b,$cpu,$confirmed,$submitted)=launch($row->{case});
    @$row{qw(begin end cpu_s confirmed submitted)}=($a,$b,$cpu,$confirmed,$submitted);
    supervise(40,'meter');
    check_source();
    die "clock_change\n" if abs(time()-now()-$clock)>0.25;
    open my $in,'<',$path or die "no_samples\n";
    <$in>;
    my @rows=map {chomp; [split /,/] } <$in>;
    die "missing_samples\n" unless @rows==37;
    my $w=window(\@rows,$a,$b);
    $row->{pre_w}=window(\@rows,$warm-3,$warm)->{watts};
    $row->{post_w}=window(\@rows,$b,$b+3)->{watts};
    @$row{keys %$w}=values %$w;
    $row->{joules_frame}=$w->{joules}/$confirmed;
    $row->{frames_joule}=$confirmed/$w->{joules};
    $row->{cpu_ms_frame}=1000*$cpu/$confirmed;
    $row->{status}='ok';
}
sub summarize {
    my ($case)=@_;
    my @r=grep {$_->{case} eq $case && $_->{status} eq 'ok'} @results;
    return unless @r==3;
    for my $key (qw(seconds watts pre_w post_w joules_frame frames_joule cpu_ms_frame confirmed)) {
        my @v=sort {$a<=>$b} map {$_->{$key}} @r;
        $stats{$case}{$key}={median=>$v[1],min=>$v[0],max=>$v[2]};
    }
}
$SIG{TERM}=$SIG{INT}=sub { die "interrupted\n" };
$SIG{ALRM}=sub { die "timeout\n" };
my @cases=qw(av1-q1 av1-q3 vp9-q1 vp9-q3 h264 hevc);
my $failed=0;
SERIES: for my $round (1..3) {
    for my $case ($round==2 ? reverse(@cases) : @cases) {
        my $row={round=>$round,case=>$case};
        eval {
            alarm 55;
            measure($row);
        };
        my $error=$@;
        alarm 0;
        if ($error) {
            $failed=1;
            $row->{status}=$error=~/^([a-z_]+)\n$/ ? $1 : 'invalid';
            if ($child) {kill 'KILL',-$child; kill 'KILL',$child; waitpid($child,0); undef $child}
            if ($meter) {kill 'TERM',$meter; waitpid($meter,0); undef $meter}
        }
        $row->{source}=$source;
        push @results,$row;
        print $csv join(',',map {$row->{$_}//''} @fields),"\n";
        summarize($case);
        save("$out/energy.json",{gpu=>$gpu,series=>\@results,three_valid_trials=>\%stats,
            complete=>scalar(@results)==18 && !$failed ? JSON::PP::true : JSON::PP::false});
        last SERIES if $error && $row->{status}!~/^(?:fixture_missing|bad_playback|incomplete_input|cpu_missing)$/;
    }
}
exit $failed;
PERL
