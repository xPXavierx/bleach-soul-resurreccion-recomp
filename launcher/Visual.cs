// Bleach look shared by the launcher and the installer: colours, option pills, the big button.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Windows.Forms;

// The window art. None of the game's art is shipped: until a dump is chosen it is drawn here; then
// it is the dump's own background picture (PS3_GAME\PIC1.PNG), kept in the data folder.
static class Arte
{
    static string Copia { get { return Path.Combine(Instalacao.Dados, "fundo.png"); } }

    public static Image Fundo(bool lateral=false)
    {
        return FundoDoDump() ?? Desenhado(lateral);
    }

    public static Image FundoDoDump()
    {
        try {
            if (File.Exists(Copia))
                using (var s = File.OpenRead(Copia))
                using (var fonte = Image.FromStream(s)) return new Bitmap(fonte);
        }
        catch { }
        return null;
    }

    // Crop coordinates are relative to the BLUS30769 PIC1 illustration.
    // At taskbar sizes favour the eyes; on larger icons leave room for the hair.
    public static Bitmap RostoIchigo(Image arte,int tamanho)
    {
        float lado=arte.Height*(tamanho<=32 ? .238f : .281f);
        float x=arte.Width*.582f-lado/2, y=arte.Height*(tamanho<=32 ? .197f : .190f)-lado/2;
        var bmp=new Bitmap(tamanho,tamanho,System.Drawing.Imaging.PixelFormat.Format32bppArgb);
        using (var g=Graphics.FromImage(bmp)) {
            g.InterpolationMode=InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode=PixelOffsetMode.Half;
            g.DrawImage(arte,new Rectangle(0,0,tamanho,tamanho),x,y,lado,lado,GraphicsUnit.Pixel);
        }
        return bmp;
    }

    // Copies the dump's PIC1.PNG once. True when the art changed.
    public static bool GuardarDoDump(string raizJogo)
    {
        try
        {
            if (File.Exists(Copia)) return false;
            string pic = Path.Combine(raizJogo, "PS3_GAME", "PIC1.PNG");
            if (!File.Exists(pic)) return false;
            Directory.CreateDirectory(Instalacao.Dados);
            File.Copy(pic, Copia, true);
            return true;
        }
        catch { return false; }
    }

    // Dark backdrop with a red slash and a blue edge, in the launcher's colours.
    static Image Desenhado(bool lateral)
    {
        var b = new Bitmap(1280, 720);
        using (var g = Graphics.FromImage(b))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (var f = new LinearGradientBrush(new Rectangle(0, 0, 1280, 720), Color.FromArgb(28, 10, 14), Color.FromArgb(6, 6, 10), 35f))
                g.FillRectangle(f, 0, 0, 1280, 720);
            var corte = new[] { new PointF(520, 720), new PointF(1010, 0), new PointF(1060, 0), new PointF(600, 720) };
            using (var f = new LinearGradientBrush(new Rectangle(500, 0, 600, 720), Color.FromArgb(150, Tema.Vermelho), Color.FromArgb(20, Tema.Vermelho), 90f))
                g.FillPolygon(f, corte);
            using (var p = new Pen(Color.FromArgb(160, Tema.Azul), 3f)) g.DrawLine(p, 600, 720, 1060, 0);
            using (var fonte = Tema.Fonte(54f,"Segoe UI Black",FontStyle.Bold))
            using (var t = new SolidBrush(Color.FromArgb(235, 235, 235)))
                g.DrawString("BLEACH", fonte, t, lateral ? 606 : 70, lateral ? 300 : 150);
            using (var fonte = Tema.Fonte(26f,"Segoe UI Semibold",FontStyle.Regular))
            using (var t = new SolidBrush(Tema.VermelhoClaro))
                g.DrawString("SOUL RESURRECCIÓN  ·  PC RECOMP", fonte, t, lateral ? 610 : 76, lateral ? 394 : 250);
        }
        return b;
    }
}

static class Tema
{
    public static readonly Color Vermelho = Color.FromArgb(200, 22, 30);
    public static readonly Color VermelhoClaro = Color.FromArgb(235, 52, 52);
    public static readonly Color Azul = Color.FromArgb(70, 170, 245);
    public static readonly Color Texto = Color.FromArgb(240, 240, 240);
    public static readonly Color TextoApagado = Color.FromArgb(160, 160, 165);

    public static FontFamily FamiliaDoJogo;
    public static Font Fonte(float pontos,string alternativa,FontStyle estilo)
    {
        return FamiliaDoJogo==null ? new Font(alternativa,pontos,estilo) : new Font(FamiliaDoJogo,pontos,FontStyle.Regular);
    }

    // GDI TextRenderer cannot select a GDI+ private font. Measure and draw
    // with the same engine so translated labels also fit narrow buttons.
    public static void TextoCentralizado(Graphics g,string texto,Font fonte,RectangleF area,Color cor)
    {
        using (var formato=new StringFormat(StringFormat.GenericTypographic)) {
            formato.Alignment=StringAlignment.Center;
            formato.LineAlignment=StringAlignment.Center;
            formato.FormatFlags|=StringFormatFlags.NoWrap;
            float largura=g.MeasureString(texto,fonte,PointF.Empty,formato).Width;
            float k=Math.Min(1,(area.Width-6)/Math.Max(1,largura));
            if (k<=0) return;
            using (var tinta=new SolidBrush(cor)) {
                if (k>=1) g.DrawString(texto,fonte,tinta,area,formato);
                else using (var menor=new Font(fonte.FontFamily,fonte.Size*k,fonte.Style,fonte.Unit))
                    g.DrawString(texto,menor,tinta,area,formato);
            }
        }
    }

    // Gold Story-menu cursor, also used on the controller selection screen.
    public static void CursorHistoria(Graphics g,float x,float meio,float k)
    {
        using (var ouro=new SolidBrush(Color.FromArgb(247,202,72)))
        using (var tinta=new Pen(Color.FromArgb(49,39,18),k)) {
            for (int i=0;i<2;i++) {
                float px=x+7*i*k;
                var ponta=new[]{new PointF(px,meio-7*k),new PointF(px+5*k,meio-7*k),
                    new PointF(px+11*k,meio),new PointF(px+3*k,meio+7*k),
                    new PointF(px-2*k,meio+7*k),new PointF(px+5*k,meio)};
                g.FillPolygon(ouro,ponta); g.DrawPolygon(tinta,ponta);
            }
        }
    }

    public static void ComandoMenu(Graphics g,Rectangle bounds,string texto,Font fonte,
        bool selecionado,bool sobre,bool principal,bool habilitado)
    {
        float k=g.DpiX/96f, w=bounds.Width, h=bounds.Height;
        if (w<4*k || h<4*k) return;
        g.SmoothingMode=SmoothingMode.AntiAlias;
        g.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;
        float corte=(principal ? 13 : 6)*k, meio=h/2;
        var area=new RectangleF(0,0,w,h);
        var pontos=new[]{new PointF(corte,2*k),new PointF(w-k,k),
            new PointF(w-corte,h-2*k),new PointF(k,h-k)};
        bool destaque=(selecionado || principal) && habilitado;
        if (destaque) {
            // Bright paper and blue ink for the main action, a quieter blue
            // selection for each saved setting. The cursor belongs to Play.
            using (var tinta=new LinearGradientBrush(area,Color.White,Color.Black,0f)) {
                tinta.InterpolationColors=principal ? new ColorBlend {
                    Positions=new[]{0f,.23f,.65f,1f},Colors=new[]{Color.FromArgb(99,176,197),
                        Color.FromArgb(217,244,249),Color.FromArgb(240,248,246),Color.FromArgb(84,170,201)}
                } : new ColorBlend {
                    Positions=new[]{0f,.48f,1f},Colors=new[]{Color.FromArgb(244,33,78,96),
                        Color.FromArgb(242,26,59,72),Color.FromArgb(221,17,33,44)}
                };
                g.FillPolygon(tinta,pontos);
            }
            if (sobre)
                using (var luz=new SolidBrush(Color.FromArgb(principal ? 48 : 26,217,248,255)))
                    g.FillPolygon(luz,pontos);
            using (var luz=new Pen(principal ? Color.White : Color.FromArgb(148,211,227),k)) {
                g.DrawLine(luz,pontos[0],pontos[1]);
                if (!principal) g.DrawLine(luz,pontos[0],pontos[3]);
            }
            using (var baseAzul=new Pen(Color.FromArgb(140,96,179,205),k))
                g.DrawLine(baseAzul,pontos[3],pontos[2]);
            if (principal) {
                CursorHistoria(g,11*k,meio,.92f*k);
                area.X+=17*k; area.Width-=21*k;
            }
        } else {
            using (var tinta=new SolidBrush(sobre ? Color.FromArgb(200,43,58,65) : Color.FromArgb(90,9,12,17)))
                g.FillPolygon(tinta,pontos);
            using (var baseCinza=new Pen(Color.FromArgb(sobre ? 190 : 93,161,175,181),k))
                g.DrawLine(baseCinza,pontos[3],pontos[2]);
        }
        var cor=destaque && principal ? Color.FromArgb(15,25,30) :
            habilitado ? Color.WhiteSmoke : Color.FromArgb(151,153,157);
        TextoCentralizado(g,texto,fonte,area,cor);
    }

    public static GraphicsPath Arredondado(RectangleF r, float raio)
    {
        var p = new GraphicsPath();
        float d = raio * 2;
        p.AddArc(r.X, r.Y, d, d, 180, 90);
        p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }
}

// Selectable option ("pill"). Selected: Bleach red with a blue underline.
class Opcao : Control
{
    public string Valor;
    public bool EstiloMenu;
    bool selecionada, sobre;
    public bool Selecionada { get { return selecionada; } set { selecionada = value; Invalidate(); } }

    public Opcao(string texto, string valor)
    {
        Text = texto; Valor = valor;
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                 ControlStyles.UserPaint | ControlStyles.SupportsTransparentBackColor | ControlStyles.ResizeRedraw, true);
        BackColor = Color.Transparent;
        Font = new Font("Segoe UI Semibold", 10.5f);
        Cursor = Cursors.Hand;
        Size = new Size(80, 34);
    }
    protected override void OnMouseEnter(EventArgs e) { sobre = true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { sobre = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        if (EstiloMenu) {
            Tema.ComandoMenu(g,ClientRectangle,Text,Font,selecionada,sobre,false,Enabled);
            return;
        }
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;
        var r = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 4f);
        using (var path = Tema.Arredondado(r, 6))
        {
            if (selecionada)
            {
                using (var b = new LinearGradientBrush(r, Tema.VermelhoClaro, Tema.Vermelho, 90f)) g.FillPath(b, path);
                using (var pen = new Pen(Color.FromArgb(255, 120, 110), 1f)) g.DrawPath(pen, path);
            }
            else
            {
                using (var b = new SolidBrush(Color.FromArgb(sobre ? 150 : 115, 12, 12, 16))) g.FillPath(b, path);
                using (var pen = new Pen(sobre ? Color.FromArgb(200, 200, 205) : Color.FromArgb(90, 90, 98), 1f)) g.DrawPath(pen, path);
            }
        }
        if (selecionada)
            using (var b = new SolidBrush(Tema.Azul)) g.FillRectangle(b, 10, Height - 3, Width - 20, 2.5f);
        if (Tema.FamiliaDoJogo!=null) {
            Tema.TextoCentralizado(g,Text,Font,new RectangleF(0,0,Width,Height-3),selecionada || sobre ? Color.White : Tema.Texto);
            return;
        }
        // A longer translation shrinks to fit the pill instead of being cut.
        Font fonte = Font; bool propria = false;
        int largura = TextRenderer.MeasureText(Text, Font).Width, livre = Width - 10;
        if (largura > livre && largura > 0)
        { fonte = new Font(Font.FontFamily, Math.Max(7f, Font.Size * livre / largura), Font.Style); propria = true; }
        TextRenderer.DrawText(g, Text, fonte, new Rectangle(0, 0, Width, Height - 3),
            selecionada || sobre ? Color.White : Tema.Texto,
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
        if (propria) fonte.Dispose();
    }
}

// Group of mutually exclusive options under a caption.
class Grupo
{
    public readonly List<Opcao> Opcoes = new List<Opcao>();
    public event Action Mudou;
    public string Valor
    {
        get { foreach (var o in Opcoes) if (o.Selecionada) return o.Valor; return null; }
        set { bool achou = false; foreach (var o in Opcoes) achou |= o.Valor == value;
              if (!achou) return; foreach (var o in Opcoes) o.Selecionada = o.Valor == value; }
    }
    public Grupo(Control pai, int x, int y, int largura, params string[] textoValor)
    {
        for (int i = 0; i < textoValor.Length; i += 2)
        {
            var o = new Opcao(textoValor[i], textoValor[i + 1]);
            o.Location = new Point(x, y); o.Width = largura; x += largura + 6;
            o.Click += delegate { Valor = o.Valor; if (Mudou != null) Mudou(); };
            pai.Controls.Add(o); Opcoes.Add(o);
        }
    }
}

class BotaoJogar : Control
{
    bool sobre, pressionado;
    public bool EstiloMenu;
    public BotaoJogar()
    {
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                 ControlStyles.UserPaint | ControlStyles.SupportsTransparentBackColor | ControlStyles.ResizeRedraw, true);
        BackColor = Color.Transparent; Cursor = Cursors.Hand;
        Font = new Font("Segoe UI Black", 20f, FontStyle.Bold);
    }
    protected override void OnMouseEnter(EventArgs e) { sobre = true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { sobre = false; pressionado = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnMouseDown(MouseEventArgs e) { pressionado = true; Invalidate(); base.OnMouseDown(e); }
    protected override void OnMouseUp(MouseEventArgs e) { pressionado = false; Invalidate(); base.OnMouseUp(e); }
    protected override void OnEnabledChanged(EventArgs e) { Invalidate(); base.OnEnabledChanged(e); }
    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        if (EstiloMenu) {
            var salvo=g.Save();
            if (pressionado) g.TranslateTransform(0,g.DpiY/96f);
            Tema.ComandoMenu(g,ClientRectangle,Text,Font,false,sobre,true,Enabled);
            g.Restore(salvo);
            return;
        }
        g.SmoothingMode = SmoothingMode.AntiAlias;
        var r = new RectangleF(3, 3, Width - 7, Height - 7);
        using (var glow = Tema.Arredondado(new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f), 11))
        using (var pen = new Pen(Color.FromArgb(Enabled ? (sobre ? 230 : 150) : 60, Tema.Azul), 2.5f))
            g.DrawPath(pen, glow);
        using (var path = Tema.Arredondado(r, 9))
        {
            Color topo = Enabled ? (pressionado ? Tema.Vermelho : (sobre ? Color.FromArgb(250, 70, 64) : Tema.VermelhoClaro)) : Color.FromArgb(90, 70, 72);
            Color base_ = Enabled ? Color.FromArgb(150, 10, 18) : Color.FromArgb(60, 45, 48);
            using (var b = new LinearGradientBrush(r, topo, base_, 90f)) g.FillPath(b, path);
            using (var pen = new Pen(Color.FromArgb(120, 255, 255, 255), 1f)) g.DrawPath(pen, path);
        }
        if (Tema.FamiliaDoJogo!=null) {
            Tema.TextoCentralizado(g,Text,Font,r,Enabled ? Color.White : Color.FromArgb(170,170,170));
            return;
        }
        TextRenderer.DrawText(g, Text, Font, Rectangle.Round(r), Enabled ? Color.White : Color.FromArgb(170, 170, 170),
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
    }
}

