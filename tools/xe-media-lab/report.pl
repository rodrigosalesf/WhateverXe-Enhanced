#!/usr/bin/perl
use strict;
use warnings;
use JSON::PP;

my ($out, $fixtures) = @ARGV;
my $json = JSON::PP->new->utf8->canonical->pretty;

sub content {
    my ($file) = @_;
    open my $in, '<:raw', $file or die "$file: $!";
    local $/;
    return <$in> // '';
}

sub emit {
    my ($file, $body) = @_;
    open my $out, '>:raw', $file or die "$file: $!";
    print {$out} $body or die "$file: $!";
    close $out or die "$file: $!";
}

# Rational PTS are canonicalized exactly for this small fixture corpus.
sub stamp {
    my ($text) = @_;
    return unless $text =~ /\A0:(\d{1,16})\/(\d{1,10})\z/ && $2 > 0;
    my ($n, $d) = (0 + $1, 0 + $2);
    my ($a, $b) = ($n, $d);
    ($a, $b) = ($b, $a % $b) while $b;
    return ($n / $a) . '/' . ($d / $a);
}

sub hash_rows {
    my ($log, $limit, $prefix) = @_;
    my %rows;
    my $bad = 0;
    for my $line (split /\n/, $log) {
        next unless $line =~ s/^\Q$prefix\E//;
        my ($index, $pts, @planes) = split / /, $line;
        next if !$prefix && $index =~ /^\d+$/ && $index > $limit;
        my $time = stamp($pts // '');
        if (!defined $time || @planes != 3 || grep { !/\A[0-9a-f]{64}\z/ } @planes) {
            $bad++;
            next;
        }
        $bad++ if exists $rows{$time};
        $rows{$time} = \@planes;
    }
    return (\%rows, $bad);
}

my $inventory = eval { $json->decode(content("$out/logs/inventory.log")) };
my @results;
for my $line (split /\n/, content("$out/runs.tsv")) {
    next if $line =~ /^case\t/;
    my ($case, $input, $registration, $policy, $selector, $async, $frames, $rc) = split /\t/, $line;
    die "Invalid trial row" unless $case =~ /\A[\w-]+\z/ && $input =~ /\A[\w.-]+\z/
        && $registration =~ /\A(?:off|request)\z/ && $policy =~ /\A(?:software|automatic|required)\z/
        && $selector =~ /\A(?:builtin|default)\z/ && $async =~ /\A[01]\z/ && $frames =~ /\A(?:1|10)\z/
        && $rc =~ /\A\d+\z/;
    my $name = join '.', $case, $input, $registration, $policy, $selector, $async, $frames;
    my $log = content("$out/logs/$name.log");
    my ($expected, $bad_ref) = hash_rows(content("$fixtures/$case.planes"), $frames, '');
    my ($actual, $bad_vt) = hash_rows($log, $frames, 'PLANES ');
    my %difference = (Y => 0, U => 0, V => 0);
    my @planes = qw(Y U V);
    my $matched = 0;
    for my $time (sort keys %$expected) {
        next unless exists $actual->{$time};
        $matched++;
        for my $plane (0..2) {
            $difference{$planes[$plane]}++ if $actual->{$time}[$plane] ne $expected->{$time}[$plane];
        }
    }
    my $comparison = 'incomplete';
    if (!$bad_ref && !$bad_vt && $matched == $frames && keys(%$actual) == $frames) {
        $comparison = (grep { $_ } values %difference) ? 'different' : 'exact';
    }
    my ($create) = $log =~ /^SESSION status=(-?\d+)$/m;
    $create = 0 if $log =~ /^LAB end=create status=0$/m;
    my @statuses = $log =~ /^(?:LAB end=\w+|LAB callback|FAIL stage=\S+)[^\n]*? status=(-?[1-9]\d*)\b/mg;
    unshift @statuses, $create if defined($create) && $create;
    my ($reported) = $log =~ /^LAB registration=\w+ reported=(true|false)$/m;
    my ($first, $last, $submitted, $decoded, $errors) = $log =~
        /^DECODE first=(\w+) last=(\w+) submitted=(\d+) decoded=(\d+) errors=(\d+)$/m;
    my @entered = $log =~ /^LAB begin=(\w+(?: packet=\d+)?)(?: hidden=(?:true|false))?$/mg;
    my @hidden = $log =~ /^LAB begin=submit packet=\d+ hidden=true$/mg;
    my @callbacks = $log =~ /^LAB callback .*? status=0 flags=\d+ surface=true$/mg;
    my ($gpu_first) = $log =~ /^VTGPU stage=first .* registryHex=(\w+)$/m;
    my ($gpu_last) = $log =~ /^VTGPU stage=drained .* registryHex=(\w+)$/m;
    my ($user) = $log =~ /^user ([0-9.]+)$/m;
    my ($sys) = $log =~ /^sys ([0-9.]+)$/m;
    my ($real) = $log =~ /^real ([0-9.]+)$/m;
    my ($failed) = $log =~ /^FAIL stage=([^\n ]+)/m;
    my $attribution = 'unresolved';
    if (defined($gpu_first) && defined($gpu_last) && $gpu_first eq $gpu_last && $inventory) {
        for my $device (@{$inventory->{entries} // []}) {
            if ($device->{registryIDStatus} == 0 && $device->{registryID} eq $gpu_first &&
                defined($device->{targetIdentitySource})) {
                $attribution = $device->{targetIdentitySource};
            }
        }
    }
    my $result = 'incomplete';
    if ($rc == 0 && $comparison eq 'exact') {
        if ($first eq 'hardware' && $last eq 'hardware') {
            $result = $policy eq 'required' ? 'vt-hardware-required-exact-planes' : 'vt-auto-hardware-exact-planes';
        } else {
            $result = 'software-exact-planes';
        }
    } elsif ($policy eq 'software' && $comparison eq 'exact' &&
             defined($first) && defined($last) && $first ne 'hardware' && $last ne 'hardware' &&
             $errors == 0 && $log =~ /^LAB end=wait status=0$/m) {
        $result = 'software-policy-exact-hardware-unreported';
    } elsif ($rc == 124 || $rc == 142) {
        $result = 'timeout';
    } elsif (defined($create) && $create != 0) {
        $result = 'create-failed';
    } elsif ($comparison eq 'different') {
        $result = 'planes-differ';
    }
    push @results, {
        case => $case, input => $input, registration => $registration, policy => $policy,
        selector => $selector, asynchronous => 0 + $async, expectedFrames => 0 + $frames,
        exit => 0 + $rc, creationStatus => $create, firstNonzeroStatus => $statuses[0],
        failureStage => $failed, lastEntered => $entered[-1], hardwareReported => $reported,
        firstHardware => $first, lastHardware => $last, submitted => $submitted,
        decoded => $decoded, hiddenSubmitted => scalar(@hidden), callbackErrors => $errors, ioSurfaceCallbacks => scalar(@callbacks),
        gpuFirst => $gpu_first, gpuLast => $gpu_last, targetAttribution => $attribution,
        wallSeconds => $real, cpuUserSeconds => $user, cpuSystemSeconds => $sys,
        comparedFrames => $matched, planeMismatches => \%difference,
        comparison => $comparison, result => $result, log => "logs/$name.log",
        engineBefore => eval { $json->decode(content("$out/logs/$name.irq-before.log")) },
        engineAfter => eval { $json->decode(content("$out/logs/$name.irq-after.log")) },
    };
}

emit("$out/resultados.json", $json->encode({ inventory => $inventory, trials => \@results }));
my @columns = qw(case input registration policy selector asynchronous expectedFrames exit
    creationStatus firstNonzeroStatus failureStage lastEntered hardwareReported
    firstHardware lastHardware submitted decoded hiddenSubmitted callbackErrors ioSurfaceCallbacks
    gpuFirst gpuLast targetAttribution wallSeconds cpuUserSeconds cpuSystemSeconds comparedFrames
    comparison result log);
my @csv = (join ',', @columns);
for my $row (@results) {
    push @csv, join ',', map { my $value = $row->{$_} // ''; $value =~ s/"/""/g; qq{"$value"} } @columns;
}
emit("$out/resultados.csv", join("\n", @csv) . "\n");

my $report = <<'REPORT';
# XeMediaLab

A coluna de atribuição usa a identidade de GPU observada na sessão e no IORegistry.
A classificação `vt-hardware-required-exact-planes` exige a propriedade de hardware e
planos Y/U/V idênticos à referência. O motor físico exige correlação adicional
com o driver proprietário da GPU. O log unificado pode conter mensagens de
outros processos. Os tempos de CPU medem o cliente, excluindo o serviço XPC.
Uma busca sem resultados para AppleGVAVPXDecoder registra apenas os locais
inventariados.

| Ensaio | Registro | Política | Quadros esperados | Sessão OSStatus | Comparação | Resultado |
| --- | --- | --- | ---: | ---: | --- | --- |
REPORT
for my $row (@results) {
    $report .= join(' | ', '', (map { $row->{$_} // 'indisponível' }
                  qw(input registration policy expectedFrames creationStatus comparison result)), '') . "\n";
}
emit("$out/RELATORIO.md", $report);
