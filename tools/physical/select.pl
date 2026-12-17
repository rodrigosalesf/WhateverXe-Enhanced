#!/usr/bin/perl
# Use only local, repeated matched trials. Never treat a report as a command.
use strict;
use warnings;
use JSON::PP;
my ($path,$key)=@ARGV;
open my $fh,'<',$path or die;
my $r=decode_json(do {local $/; <$fh>});
my %cases=map { $_->{case}=>$_->{status} } @{$r->{cases}};
my %rows=map { $_->{case}=>$_ } @{$r->{player}};
sub eligible {
    my ($name)=@_;
    my $row=$rows{"$key-$name"} or return;
    return unless ($row->{status} // '') =~ /^(concluido|parcial)$/ && !$row->{trace}
        && !$row->{redraws} && !$row->{missingCallbacks} && $row->{expectedFrames}
        && $row->{framesRead}==$row->{expectedFrames} && $row->{cpuMsPerConfirmed}
        && $row->{elapsedSeconds} && $row->{elapsedSeconds} <= $row->{nominalSeconds}*1.05
        && ($row->{confirmedInputPct} // 0) >= 99;
    return $row;
}
my $best='default';
my $score=1;
for my $mode (qw(adaptive planar native-pack native borrowed)) {
    next if $key !~ /^vp9-/ && $mode !~ /^(adaptive|planar)$/;
    my $control=$mode eq 'adaptive' ? 'check' : "$mode-check";
    next unless exists $rows{"$key-$control"} && $rows{"$key-$control"}{trace}
        && ($cases{"$key-$control"} // '') =~ /^(concluido|parcial)$/
        && !exists $cases{"$key-$control-integrity"};
    my $worst=0;
    for my $suffix ('','-repeat') {
        my $base=eligible("q3$suffix");
        my $trial=eligible("$mode$suffix");
        if (!$base || !$trial || $trial->{confirmed} < $base->{confirmed}
            || $trial->{elapsedSeconds} > 1.02*$base->{elapsedSeconds}) {
            $worst=1;
            last;
        }
        my $ratio=$trial->{cpuMsPerConfirmed}/$base->{cpuMsPerConfirmed};
        $worst=$ratio if $ratio>$worst;
    }
    if ($worst>0 && $worst<=0.95 && $worst<$score) { ($best,$score)=($mode,$worst) }
}
print "$best\n";
