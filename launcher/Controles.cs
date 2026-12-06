// Each character is the PS3 command reached by one physical button. Changes
// remain in the dialog until Save, including when switching between pages.
using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

sealed class Controles : Form
{
    internal const string Padrao = "0123456789abcdef";
    static readonly string[][] Nomes = {
        new[] { "Select / View / −", "L3 / LS", "R3 / RS", "Start / Menu / +", "↑", "→", "↓", "←", "L2 / LT / ZL", "R2 / RT / ZR", "L1 / LB / L", "R1 / RB / R", "△ / Y / X", "○ / B / A", "× / A / B", "□ / X / Y" },
        new[] { "Select / Share", "L3", "R3", "Start / Options", "↑", "→", "↓", "←", "L2", "R2", "L1", "R1", "△", "○", "×", "□" },
        new[] { "View", "LS", "RS", "Menu", "↑", "→", "↓", "←", "LT", "RT", "LB", "RB", "Y", "B", "A", "X" },
        new[] { "−", "LS", "RS", "+", "↑", "→", "↓", "←", "ZL", "ZR", "L", "R", "X", "A", "B", "Y" }
    };
    static readonly int[] Ordem = { 14,13,15,12,10,11,8,9,4,6,7,5,1,2,3,0 };
    readonly EscolhaControle[] escolhas = new EscolhaControle[4];
    readonly ComboBox[] comandos = new ComboBox[16];
    readonly Label[] botoes = new Label[16];
    readonly PreviaControle previa = new PreviaControle();
    readonly CenaControle cena = new CenaControle();
    readonly Panel paginas = new Panel { Dock = DockStyle.Fill, Margin = Padding.Empty, AutoScroll = true };
    readonly Opcoes cfg;
    readonly Control paginaLayout, paginaMapa, paginaCompleta;
    readonly DiagramaControle diagrama=new DiagramaControle();
    readonly AbaControle[] revisao=new AbaControle[3];
    readonly Label nomeMapa;
    int familia;
    string mapa;
    bool atualizando;

    static bool Valido(string valor)
    {
        if (valor == null || valor.Length != 16) return false;
        foreach (char c in Padrao) if (valor.IndexOf(c) < 0) return false;
        return true;
    }
    static TableLayoutPanel Grade(int colunas, int linhas)
    {
        return new TableLayoutPanel { Dock = DockStyle.Fill, Margin = Padding.Empty, ColumnCount = colunas, RowCount = linhas };
    }
    static Label Rotulo(string texto, float tamanho, Color cor)
    {
        return new Label { Text=texto, ForeColor=cor, BackColor=Color.Transparent,
            Font=RecursosControle.Fonte(tamanho,GraphicsUnit.Point), UseCompatibleTextRendering=true, TextAlign=ContentAlignment.MiddleLeft,
            Dock=DockStyle.Fill, Margin=Padding.Empty, AutoEllipsis=true };
    }
    static Button Botao(string chave, bool primario)
    {
        var b = new Button { Text=L.T(chave), AutoSize=true, AutoSizeMode=AutoSizeMode.GrowAndShrink,
            BackColor=primario ? Color.FromArgb(221,229,232) : EstiloControle.Fundo,
            ForeColor=primario ? EstiloControle.Fundo : Tema.Texto, FlatStyle=FlatStyle.Flat,
            Cursor=Cursors.Hand, Padding=new Padding(14,4,14,4), UseVisualStyleBackColor=false, UseCompatibleTextRendering=true,
            MinimumSize=new Size(86,34), Margin=new Padding(0,0,0,0), Anchor=AnchorStyles.None };
        b.FlatAppearance.BorderColor=primario ? Color.WhiteSmoke : EstiloControle.Linha;
        b.FlatAppearance.MouseOverBackColor=primario ? EstiloControle.Azul : EstiloControle.Painel;
        return b;
    }
    public Controles(Opcoes opcoes)
    {
        SuspendLayout();
        cfg=opcoes; mapa=Valido(cfg["botoes"]) ? cfg["botoes"] : Padrao;
        Font=RecursosControle.Fonte(9.25f,GraphicsUnit.Point); ForeColor=Tema.Texto; BackColor=EstiloControle.Fundo;
        Text=Instalacao.Titulo; StartPosition=FormStartPosition.CenterParent;
        MinimizeBox=false; ShowInTaskbar=false; ShowIcon=false;
        ClientSize=new Size(888,556);
        var raiz=Grade(1,6);
        foreach(int h in new[]{64,34,1}) raiz.RowStyles.Add(new RowStyle(SizeType.Absolute,h));
        raiz.RowStyles.Add(new RowStyle(SizeType.Percent,100));
        raiz.RowStyles.Add(new RowStyle(SizeType.Absolute,1));
        raiz.RowStyles.Add(new RowStyle(SizeType.Absolute,60));
        Controls.Add(raiz);

        var cabeca=Grade(2,1);
        cabeca.Padding=new Padding(30,0,26,0);
        cabeca.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        cabeca.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        var titulo=Rotulo(L.T("controles"),22,Tema.Texto);
        cabeca.Controls.Add(titulo,0,0);
        var teclado=Botao("pad_guia",false);
        teclado.Click+=delegate { AvisoLauncher.Mostrar(this,L.T("guia_controles"),L.T("pad_guia")); };
        cabeca.Controls.Add(teclado,1,0); raiz.Controls.Add(cabeca,0,0);

        var abas=new FlowLayoutPanel { Dock=DockStyle.Fill, WrapContents=false, Margin=Padding.Empty, Padding=new Padding(24,0,0,0) };
        var visao=new AbaControle(L.T("pad_layout")) { Size=new Size(155,34), TabIndex=0 };
        var remap=new AbaControle(L.T("pad_remap")) { Size=new Size(176,34), TabIndex=1 };
        var completo=new AbaControle(L.T("pad_completo")) { Size=new Size(150,34), TabIndex=2 };
        abas.Controls.Add(visao); abas.Controls.Add(remap); abas.Controls.Add(completo); raiz.Controls.Add(abas,0,1);
        raiz.Controls.Add(Divisor(),0,2); raiz.Controls.Add(paginas,0,3);
        paginaLayout=MontarLayout();
        nomeMapa=Rotulo("",10.5f,Tema.Texto);
        paginaMapa=MontarMapa();
        paginaCompleta=MontarCompleto();
        paginas.Controls.Add(paginaLayout); paginas.Controls.Add(paginaMapa); paginas.Controls.Add(paginaCompleta);
        visao.CheckedChanged+=delegate { if(visao.Checked) MostrarPagina(paginaLayout); };
        remap.CheckedChanged+=delegate { if(remap.Checked) MostrarPagina(paginaMapa); };
        completo.CheckedChanged+=delegate {
            if (!completo.Checked) return;
            if (familia!=0) revisao[familia-1].Checked=true;
            MostrarPagina(paginaCompleta);
        };
        raiz.Controls.Add(Divisor(),0,4);
        var rodape=Grade(4,1); rodape.Padding=new Padding(26,0,26,0);
        rodape.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize)); rodape.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
        rodape.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize)); rodape.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        var reset=Botao("pad_padrao",false); reset.Click+=delegate { mapa=Padrao; escolhas[0].Checked=true; Atualizar(); };
        var cancelar=Botao("cancelar",false); cancelar.DialogResult=DialogResult.Cancel; cancelar.Margin=new Padding(0,0,8,0);
        var salvar=Botao("pad_salvar",true); salvar.Click+=delegate { Salvar(); };
        rodape.Controls.Add(reset,0,0); rodape.Controls.Add(cancelar,2,0); rodape.Controls.Add(salvar,3,0);
        raiz.Controls.Add(rodape,0,5); AcceptButton=salvar; CancelButton=cancelar;
        escolhas[Math.Max(0,Array.IndexOf(EstiloControle.Familias,cfg["icones"]))].Checked=true;
        visao.Checked=true;
        AutoScaleDimensions=new SizeF(96,96);
        AutoScaleMode=AutoScaleMode.Dpi;
        ResumeLayout(true);
    }
    static Control Divisor() { return new Panel { BackColor=EstiloControle.Linha, Dock=DockStyle.Fill, Margin=Padding.Empty }; }
    void MostrarPagina(Control ativa)
    {
        foreach (Control pagina in paginas.Controls) pagina.Visible=pagina==ativa;
        ativa.BringToFront();
        paginas.AutoScrollMinSize=ativa.MinimumSize;
        paginas.AutoScrollPosition=Point.Empty;
    }
    Control MontarCompleto()
    {
        var g=Grade(1,2); g.MinimumSize=new Size(690,336);
        g.RowStyles.Add(new RowStyle(SizeType.Absolute,39)); g.RowStyles.Add(new RowStyle(SizeType.Percent,100));
        var barra=new FlowLayoutPanel { Dock=DockStyle.Fill,WrapContents=false,Margin=Padding.Empty,Padding=new Padding(22,2,0,0) };
        for (int i=0;i<revisao.Length;i++) {
            int id=i+1;
            var opcao=revisao[i]=new AbaControle(EstiloControle.Nome(id)) { Size=new Size(118,34) };
            opcao.CheckedChanged+=delegate { if(opcao.Checked) diagrama.Selecionar(id); };
            barra.Controls.Add(opcao);
        }
        revisao[0].Checked=true;
        g.Controls.Add(barra,0,0);g.Controls.Add(diagrama,0,1);
        return g;
    }
    Control MontarLayout()
    {
        var g=Grade(1,2); g.MinimumSize=new Size(674,292);
        g.RowStyles.Add(new RowStyle(SizeType.Percent,100));
        g.RowStyles.Add(new RowStyle(SizeType.Absolute,94));
        cena.ColumnCount=3; cena.RowCount=6;
        cena.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,4));
        cena.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,36));
        cena.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,60));
        cena.RowStyles.Add(new RowStyle(SizeType.Percent,50));
        for(int i=0;i<4;i++) {
            int id=i; var opcao=escolhas[i]=new EscolhaControle(i);
            cena.RowStyles.Add(new RowStyle(SizeType.Absolute,47));
            opcao.CheckedChanged+=delegate { if(opcao.Checked) { familia=id; Atualizar(); } };
            cena.Controls.Add(opcao,1,i+1);
        }
        cena.RowStyles.Add(new RowStyle(SizeType.Percent,50));
        g.Controls.Add(cena,0,0); g.Controls.Add(previa,0,1); return g;
    }
    Control MontarMapa()
    {
        var page=Grade(1,2);page.Padding=new Padding(24,9,24,12);page.MinimumSize=new Size(674,344);
        page.RowStyles.Add(new RowStyle(SizeType.Absolute,36));page.RowStyles.Add(new RowStyle(SizeType.Percent,100));
        var cabeca=Grade(2,1);cabeca.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,28));cabeca.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,72));
        var nota=Rotulo(L.T("pad_troca"),9,EstiloControle.Suave); nota.TextAlign=ContentAlignment.MiddleRight;
        cabeca.Controls.Add(nomeMapa,0,0);cabeca.Controls.Add(nota,1,0);page.Controls.Add(cabeca,0,0);
        var g=Grade(5,9);g.BackColor=EstiloControle.Painel;g.Padding=new Padding(12,5,12,6);
        for(int col=0;col<5;col++) g.ColumnStyles.Add(col==2 ? new ColumnStyle(SizeType.Absolute,25) : new ColumnStyle(SizeType.Percent,25));
        g.RowStyles.Add(new RowStyle(SizeType.Absolute,25));
        for(int j=1;j<=8;j++) g.RowStyles.Add(new RowStyle(SizeType.Percent,12.5f));
        foreach(int col in new[]{0,3}) {
            g.Controls.Add(Rotulo(L.T("pad_fisico"),9,EstiloControle.Suave),col,0);
            g.Controls.Add(Rotulo(L.T("pad_jogo"),9,EstiloControle.Suave),col+1,0);
        }
        for(int i=0;i<16;++i) {
            int fisico=Ordem[i], col=i/8*3, linha=i%8+1;
            botoes[fisico]=Rotulo("",9.25f,Tema.Texto);g.Controls.Add(botoes[fisico],col,linha);
            var combo=comandos[fisico]=new ComboBox { DropDownStyle=ComboBoxStyle.DropDownList, FlatStyle=FlatStyle.Flat,
                BackColor=Color.FromArgb(43,44,52), ForeColor=Tema.Texto, Anchor=AnchorStyles.Left|AnchorStyles.Right,
                Margin=new Padding(0,1,1,1), IntegralHeight=true, MaxDropDownItems=16, DrawMode=DrawMode.OwnerDrawFixed };
            combo.DrawItem+=delegate(object obj, DrawItemEventArgs e) {
                if(e.Index<0) return;
                e.DrawBackground();
                using (var tinta=new SolidBrush(e.ForeColor))
                using (var formato=new StringFormat {LineAlignment=StringAlignment.Center,FormatFlags=StringFormatFlags.NoWrap})
                    e.Graphics.DrawString((string)combo.Items[e.Index],combo.Font,tinta,e.Bounds,formato);
                e.DrawFocusRectangle();
            };
            foreach(int id in Ordem) combo.Items.Add(Nomes[1][id]);
            combo.SelectedIndexChanged+=delegate {
                if(atualizando || combo.SelectedIndex<0) return;
                char novo=Padrao[Ordem[combo.SelectedIndex]]; int outro=mapa.IndexOf(novo);
                var m=mapa.ToCharArray();m[outro]=m[fisico];m[fisico]=novo;
                mapa=new string(m);Atualizar();
            };
            g.Controls.Add(combo,col+1,linha);
        }
        page.Controls.Add(g,0,1);return page;
    }
    void Atualizar()
    {
        atualizando=true;
        nomeMapa.Text=EstiloControle.Nome(familia);
        for (int i=0;i<16;++i) {
            botoes[i].Text=Nomes[familia][i];
            comandos[i].AccessibleName=L.T("pad_fisico")+" "+botoes[i].Text+" — "+L.T("pad_jogo");
            comandos[i].SelectedIndex=Array.IndexOf(Ordem,Padrao.IndexOf(mapa[i]));
        }
        previa.Atualizar(familia,mapa);
        cena.Selecionar(familia);
        atualizando=false;
    }
    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr janela, int atributo, ref int valor, int tamanho);
    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        if(Environment.OSVersion.Platform==PlatformID.Win32NT) {
            int escuro=1;
            try { DwmSetWindowAttribute(Handle,20,ref escuro,sizeof(int)); } catch(DllNotFoundException) {}
        }
    }
    protected override void OnLoad(EventArgs e)
    {
        base.OnLoad(e);
        Rectangle area=Screen.FromControl(Owner??this).WorkingArea;
        Size min=SizeFromClientSize(new Size((int)(720*JanelaLauncher.K),(int)(400*JanelaLauncher.K)));
        MinimumSize=new Size(Math.Min(area.Width,min.Width),Math.Min(area.Height,min.Height));
        Size=new Size(Math.Min(Width,area.Width),Math.Min(Height,area.Height));
    }
    void Salvar()
    {
        string anterior=cfg["botoes"], icones=cfg["icones"];
        cfg["botoes"]=mapa==Padrao ? null : mapa;
        cfg["icones"]=familia==0 ? null : EstiloControle.Familias[familia];
        try { cfg.Gravar(); DialogResult=DialogResult.OK; }
        catch(Exception ex) {
            cfg["botoes"]=anterior; cfg["icones"]=icones;
            AvisoLauncher.Mostrar(this,ex.Message,Text,MessageBoxButtons.OK,MessageBoxIcon.Error);
        }
    }
}
