# Bundle the recorded JSON without requiring a web server or an internet connection.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$suites = foreach ($suite in 'itu','ebu','bench') {
    [IO.File]::ReadAllText((Join-Path $root "docs\accuracy\$suite.json")).Trim().Replace('<','\u003c')
}
$template = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'accuracy.html.in'))
$page = $template.Replace('@@ARCHIVES@@', ($suites -join ","))
[IO.File]::WriteAllText((Join-Path $root 'docs\Accuracy.html'), $page, [Text.UTF8Encoding]::new($false))
