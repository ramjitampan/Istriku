use strict;
use warnings;
use IO::Socket::INET;
use JSON::PP;
$|=1;
alarm 15;
my $srv=IO::Socket::INET->new(LocalAddr=>'127.0.0.1', LocalPort=>0, Listen=>2) or die $!;
print $srv->sockport,"\n";
for my $i (1..3) {
    my $s=$srv->accept or die;
    die unless <$s> =~ m{^POST /api/chat };
    my $size;
    while (<$s>) {
        last if /^\r?$/;
        $size=$1 if /^Content-Length: (\d+)/i;
    }
    read($s,my $body,$size)==$size or die;
    my $q=decode_json($body);
    die unless $q->{model} eq 'qwen3:4b' && $q->{options}{num_ctx}==4096 &&
        $q->{stream} && $q->{keep_alive} eq '2m' && $body =~ /Hana/ && $body !~ /RAHASIA/;
    die if $i==2 && $q->{messages}[2]{content} ne 'Halo dunia';
    print $s "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n";
    print $s '{"message":{"thinking":"RAHASIA"},"done":false}',"\n";
    print $s '{"message":{"content":"Halo ';
    select undef,undef,undef,.03;
    print $s '"},"done":false}',"\n";
    print $s '{"message":{"content":"dunia"},"done":true}' unless $i==3;
    close $s;
}
