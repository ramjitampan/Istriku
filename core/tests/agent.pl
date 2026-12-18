use strict;
use warnings;
use JSON::PP;
use IO::Socket::INET;
use IPC::Open2;
use File::Temp qw(tempdir);
use IO::Handle;
$SIG{PIPE}='IGNORE';
alarm 24;
my ($exe,$config)=@ARGV;
my $tmp=tempdir(CLEANUP=>1);
my $srv=IO::Socket::INET->new(LocalAddr=>'127.0.0.1',LocalPort=>0,Listen=>2) or die $!;
open my $file,'<',$config or die;
my $cfg=decode_json(do {local $/; <$file>});
$cfg->{port}=$srv->sockport;
$cfg->{database}="$tmp/test.db";
$cfg->{permissions}{workspace}=$tmp;
$cfg->{agent}{max_calls}=2;
open my $out,'>',"$tmp/cfg" or die;
print $out encode_json($cfg);
close $out;
my $pid=open2(my $in,my $send,$exe,"$tmp/cfg","--stdio");
$send->autoflush(1);
sub request {
    my ($text)=@_;
    print $send "$text\n" if defined $text;
    my $s=$srv->accept or die;
    my $size;
    while (<$s>) { last if /^\r?$/; $size=$1 if /^Content-Length: (\d+)/i; }
    read($s,my $body,$size)==$size or die;
    my $q=decode_json($body);
    die "persona" unless $q->{messages}[0]{content}=~/Yukihana.*Ramzy/s;
    print $s "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n";
    return ($s,$q);
}
sub chunk {
    my ($s,$msg,$done)=@_;
    print $s encode_json({message=>$msg,done=>$done?JSON::PP::true:JSON::PP::false}),"\n";
    close $s if $done;
}
sub call {
    my ($name,$arg)=@_;
    return {tool_calls=>[{function=>{name=>$name,index=>0,arguments=>$arg}}]};
}
sub until_event {
    my ($name)=@_;
    while (<$in>) {
        my $e=decode_json($_);
        die "payload leaked" if /INTERNAL/;
        return $e if $e->{event} eq $name;
        die "unexpected while waiting for $name at ".(caller)[2]." $_" if $e->{event} eq 'error' || $e->{event} eq 'done';
    }
    die "EOF";
}
sub finish {
    die unless until_event('tool')->{ok};
    die unless length until_event('delta')->{text};
    until_event('done');
}
my ($s,$q)=request("Yuki, aku gabut banget. Menurutmu kita ngapain?");
die unless $q->{messages}[-1]{role} eq 'user' && $q->{think} && !$q->{tools};
die unless $q->{messages}[-1]{content} eq "Yuki, aku gabut banget. Menurutmu kita ngapain?";
my $initial=$q->{options}{num_predict};
chunk($s,{thinking=>'INTERNAL'},0);
print $s encode_json({message=>{},done=>JSON::PP::true,done_reason=>"length",eval_count=>$initial}),"\n";
close $s;
($s,$q)=request();
die unless $q->{messages}[-1]{role} eq 'assistant' && $q->{messages}[-1]{thinking} eq 'INTERNAL';
die unless $initial+$q->{options}{num_predict}==2048 && !$q->{tools};
die unless $initial==256;
chunk($s,{content=>"INTERNAL</thi"},0);
chunk($s,{content=>"nk>Main tebak kata, yuk!"},1);
die unless until_event("delta")->{text} eq "Main tebak kata, yuk!";
until_event("done");
($s,$q)=request("Aku kangen rumah. Aku cuma pengin ngobrol, nggak minta nasihat.");
die unless $q->{messages}[-1]{role} eq 'user' && !grep {exists $_->{thinking}} @{$q->{messages}};
chunk($s,{content=>"Aku dengerin."},1);
until_event("done");
($s,$q)=request("Ulangi jawaban tadi.");
die unless $q->{messages}[-2]{content} eq "Aku dengerin." && !grep {exists $_->{thinking}} @{$q->{messages}};
chunk($s,{content=>"Aku dengerin."},1);
until_event("done");
($s,$q)=request("Yuki, aku gabut, bantu analisis masalah teknis ini.");
die unless $q->{messages}[-1]{role} eq 'user' && !grep {exists $_->{thinking}} @{$q->{messages}};
chunk($s,{content=>"Apa masalahnya?"},1);
until_event("done");
($s,$q)=request("Yuki, berapa RAM laptopku yang masih tersedia sekarang?");
die unless $q->{options}{num_predict}==2048 && $q->{options}{num_ctx}==4096;
chunk($s,call('system_info',{}),1);
die unless until_event("tool")->{ok};
die unless until_event("delta")->{text}=~/tersedia \d+ MiB dari total \d+ MiB/;
until_event("done");
($s,$q)=request("Buka aplikasi Zed.");
my ($launch)=grep {$_->{function}{name} eq "application_launch"} @{$q->{tools}};
die unless encode_json($launch->{function}{parameters}{properties}{app}{enum}) eq '["zed"]';
chunk($s,call("application_launch",{app=>"terminal"}),1);
die unless until_event("error")->{message}=~/tidak cocok/;
($s)=request("Tolong bukakan Zed, Yuki.");
chunk($s,call("application_launch",{app=>"Zed"}),1);
die unless until_event("confirm")->{arguments}{app} eq "zed";
print $send "/tidak\n";
until_event("error");
print $send "Buka aplikasi AsalAsalan.\n";
until_event("error");
($s)=request("Buka terminal");
chunk($s,{tool_calls=>[
    {function=>{index=>0,name=>"terminal_open",arguments=>{}}},
    {function=>{index=>1,name=>"application_launch",arguments=>{app=>"terminal"}}}
]},1);
die unless until_event("error")->{message}=~/berulang/;
($s)=request("Buatkan file surat-yuki.txt berisi pesan singkat darimu.");
chunk($s,call("create_file",{path=>"surat-yuki.txt",content=>"Aku di sini."}),1);
die unless until_event("delta")->{text}=~/surat-yuki\.txt/;
until_event("done");
open my $letter,'<',"$tmp/surat-yuki.txt" or die;
die unless <$letter> eq "Aku di sini.";
close $letter;
($s)=request("Buat file bukti.txt lalu jelaskan isinya");
chunk($s,call("create_file",{path=>"bukti.txt",content=>"satu"}),1);
($s,$q)=request();
die if $q->{tools};
die unless $q->{messages}[-1]{tool_name} eq 'create_file';
chunk($s,{content=>"INTERNAL"},0);
print $s encode_json({message=>{},done=>JSON::PP::true,done_reason=>"length",eval_count=>2048}),"\n";
close $s;
die unless until_event("delta")->{text}=~/bukti\.txt/ && -s "$tmp/bukti.txt"==4;
until_event("done");
($s)=request("Hitung 137 * 29");
chunk($s,call("calculator",{expression=>"137*29"}),1);
die unless until_event("delta")->{text}=~/3973/;
until_event("done");
($s)=request("Buat file catatan.txt berisi halo");
chunk($s,call("create_file",{path=>"catatan.txt",content=>"halo"}),1);
die unless until_event("delta")->{text}=~/catatan.txt/ && -s "$tmp/catatan.txt"==4;
until_event("done");
($s)=request("Cek RAM dan jelaskan apakah cukup untuk kompilasi");
chunk($s,call('system_info',{}),1);
($s,$q)=request();
die unless $q->{think} && $q->{messages}[-2]{role} eq "assistant" &&
    $q->{messages}[-2]{tool_calls}[0]{function}{name} eq "system_info" &&
    $q->{messages}[-1]{role} eq "tool" && $q->{messages}[-1]{tool_name} eq "system_info" &&
    exists decode_json($q->{messages}[-1]{content})->{data}{available_mib};
chunk($s,{content=>"Penjelasan"},1);
until_event("done");
# A length-limited planner must never execute even a syntactically valid call.
($s)=request("Buat file putus.txt berisi tes");
chunk($s,call("create_file",{path=>"putus.txt",content=>"tes"}),0);
print $s encode_json({message=>{thinking=>"INTERNAL"},done=>JSON::PP::true,
    done_reason=>"length",prompt_eval_count=>494,eval_count=>2048}),"\n";
close $s;
die unless until_event("error")->{message}=~/token/ && !-e "$tmp/putus.txt";
($s)=request("Buat file tes");
chunk($s,{content=>'INTERNAL'},0);
chunk($s,call('create_file','{"path":"tes",'),0);
select undef,undef,undef,.05;
die if -e "$tmp/tes";
chunk($s,call('create_file','"content":"abc"}'),1);
finish();
die unless -s "$tmp/tes"==3;
for my $reply ('/tidak','/ya') {
    ($s)=request("hapus file tes");
    chunk($s,call('delete_file',{path=>'tes'}),1);
    die unless until_event('confirm')->{tool} eq 'delete_file' && -f "$tmp/tes";
    print $send "$reply\n";
    if ($reply eq '/ya') { finish(); die if -e "$tmp/tes"; }
    else { until_event('error'); die unless -f "$tmp/tes"; }
}
($s)=request("buat file x");
chunk($s,call("create_file",{path=>"x"}),1);
until_event("error");
die if -e "$tmp/x";
($s)=request("buat file x");
chunk($s,call("create_file",{path=>"x",content=>"x"}),0);
close $s;
until_event("error");
die if -e "$tmp/x";
($s)=request("hitung 1+2 lalu hitung 2+2 dan jelaskan");
chunk($s,call("delete_file",{path=>"x"}),1);
until_event("error");
($s)=request("hitung 1+2 lalu hitung 2+2 dan jelaskan");
for (1..2) {
    chunk($s,call("calculator",{expression=>"$_+2"}),1);
    die unless until_event("tool")->{ok};
    ($s,$q)=request();
}
die if $q->{tools};
chunk($s,call("calculator",{expression=>"3+2"}),1);
# The third call is forbidden. Report just the two completed results.
my $summary=until_event("delta")->{text};
die unless $summary=~/Hasilnya 3\. Hasilnya 4\./ && $summary!~/Hasilnya 5/;
until_event("done");
($s)=request("Halo");
chunk($s,{thinking=>"INTERNAL"},0);
until_event("thinking");
print $send "/batal\n";
die unless until_event("error")->{message}=~/Dibatalkan/;
close $s;
($s)=request("Buat file klaim");
chunk($s,{content=>"File sudah dibuat"},1);
until_event("error");
die if -e "$tmp/klaim";
($s)=request("Buat file mentah");
chunk($s,{content=>'<tool_call>{"name":"create_file","arguments":{}}</tool_call>'},1);
until_event("error");
die if -e "$tmp/mentah";
($s)=request("Halo");
chunk($s,{content=>"<thi"},0);
chunk($s,{content=>"nk>INTERNAL"},1);
until_event("error");
($s)=request("simpan fakta baru");
chunk($s,call("memory_write",{key=>"pref_teh",value=>"tawar"}),1);
until_event("confirm");
print $send "/ya\n";
finish();
($s,$q)=request("Bagaimana teh favoritku?");
die "relevant fact missing" unless $q->{messages}[0]{content}=~/tawar/;
chunk($s,{content=>"Tawar"},1);
until_event("done");
($s)=request("Halo lagi");
chunk($s,{content=>"Baik"},1);
until_event("done");
close $send;
waitpid($pid,0);
die if $?;
